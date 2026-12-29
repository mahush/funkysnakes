#include "orbital_websocket/link_server.hpp"

#include <crow.h>

#include <algorithm>
#include <filesystem>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace snake {
namespace orbital {
namespace websocket {

namespace {

// The player a phone's message names
PlayerId playerOf(const PhoneToHostMessage& message) {
  return std::visit([](const auto& fact) { return fact.player; }, message);
}

// Content type of a page file; empty leaves it to the WebSocket library, which knows every other type of a page
std::string contentTypeOf(const std::string& path) {
  // Browsers run a module only if it comes as JavaScript, and the library does not know its extension
  return std::filesystem::path{path}.extension() == ".mjs" ? "text/javascript" : "";
}

// Whether a file of the page directory is one a browser loads for a page. A page directory may hold the page's sources,
// tests and installed packages too, which are not served.
bool isPageFile(const std::filesystem::path& path) {
  static const std::set<std::string> PAGE_FILE_EXTENSIONS{
      ".css",
      ".html",
      ".ico",
      ".js",
      ".mjs",
      ".png",
      ".svg",
      ".wasm",
  };
  const bool in_hidden_or_package_directory = std::any_of(path.begin(), path.end(), [](const auto& segment) {
    return segment == "node_modules" || segment.string().rfind('.', 0) == 0;
  });
  return !in_hidden_or_package_directory && PAGE_FILE_EXTENSIONS.count(path.extension().string()) > 0;
}

// Whether a path lies inside a directory, both without links and dot segments
bool liesInside(const std::filesystem::path& path, const std::filesystem::path& directory) {
  return std::mismatch(directory.begin(), directory.end(), path.begin(), path.end()).first == directory.end();
}

// Respond with the file of a path inside the page directory, or not found. A path that leads outside the directory is
// turned into one that stays inside, and a file that a link inside leads to outside it is not found.
void respondWithPageFile(const std::filesystem::path& page_directory, std::string path, crow::response& response) {
  crow::utility::sanitize_filename(path);
  std::error_code error;
  const std::filesystem::path directory = std::filesystem::weakly_canonical(page_directory, error);
  const std::filesystem::path file =
      error ? std::filesystem::path{} : std::filesystem::weakly_canonical(directory / path, error);
  if (error || !liesInside(file, directory) || !isPageFile(file.lexically_relative(directory))) {
    response.code = 404;
  } else {
    response.set_static_file_info_unsafe(file.string(), contentTypeOf(path));
  }
  response.end();
}

// Passes each line the WebSocket library logs to a function
class FunctionLogHandler : public crow::ILogHandler {
 public:
  explicit FunctionLogHandler(std::function<void(const std::string&)> log_line_fn)
      : log_line_fn_{std::move(log_line_fn)} {}

  void log(const std::string& message, crow::LogLevel level) override {
    log_line_fn_(std::string{"The WebSocket library "} +
                 (level <= crow::LogLevel::Warning ? "warns" : "reports an error") + ": " + message);
  }

 private:
  std::function<void(const std::string&)> log_line_fn_;
};

}  // namespace

void routeLibraryLog(std::function<void(const std::string&)> log_line_fn) {
  static std::unique_ptr<FunctionLogHandler> handler;
  handler = std::make_unique<FunctionLogHandler>(std::move(log_line_fn));
  crow::logger::setHandler(handler.get());
}

namespace {

// The connection to a phone while there is one: opened and closed by the WebSocket library's thread, used by the thread
// that runs the io_context
class PhoneSocket {
 public:
  void opened(crow::websocket::connection& connection) {
    const std::scoped_lock lock{mutex_};
    connection_ = &connection;
  }

  // The library destroys the connection only after this call
  void closed() {
    const std::scoped_lock lock{mutex_};
    connection_ = nullptr;
  }

  // Whether there was a connection to send the text on
  bool sendText(std::string text) {
    const std::scoped_lock lock{mutex_};
    if (connection_ == nullptr) {
      return false;
    }
    connection_->send_text(std::move(text));
    return true;
  }

  void close(const std::string& reason, std::uint16_t code) {
    const std::scoped_lock lock{mutex_};
    if (connection_ != nullptr) {
      connection_->close(reason, code);
    }
  }

 private:
  std::mutex mutex_;
  crow::websocket::connection* connection_{nullptr};
};

}  // namespace

struct LinkServer::Link {
  Link(PhoneId id_of_phone, PlayerId wanted_player) : phone{id_of_phone}, player{std::move(wanted_player)} {}

  const PhoneId phone;
  const PlayerId player;
  PhoneSocket socket;

  // Used by the thread that runs the io_context only
  bool joined{false};
  LinkEndLog log;
  ClockConnection* clock_connection{nullptr};  // The phone's first one, also once it closed
  ClockProbeLog clock_probe_log;
};

struct LinkServer::ClockConnection {
  explicit ClockConnection(PlayerId player_of_phone) : player{std::move(player_of_phone)} {}

  const PlayerId player;
  PhoneSocket socket;
  Link* link{nullptr};  // Of the phone it probes, if any; used by the thread that runs the io_context only
};

// The WebSocket library: accepts the phones' connections and posts what happens on them to the io_context
class LinkServer::WebSockets {
 public:
  WebSockets(LinkServer& server,
             const ListenEndpoint& endpoint,
             const std::optional<std::filesystem::path>& page_directory) {
    app_.loglevel(crow::LogLevel::Warning);
    app_.signal_clear();  // Signals are the executable's, not the library's

    CROW_WEBSOCKET_ROUTE(app_, "/link")
        .max_payload(MAX_TEXT_BYTES)
        .onaccept([this](const crow::request& request, void** userdata) {
          const char* player = request.url_params.get("player");
          if (player == nullptr) {
            return false;
          }
          const PhoneId phone{static_cast<int>(links_.size())};
          *userdata = links_.emplace_back(std::make_unique<Link>(phone, player)).get();
          return true;
        })
        .onopen([&server](crow::websocket::connection& connection) {
          Link& link = linkOf(connection);
          link.socket.opened(connection);
          asio::post(server.io_context_, [&server, &link] { server.askToJoin(link); });
        })
        .onmessage([&server](crow::websocket::connection& connection, const std::string& text, bool /* is_binary */) {
          Link& link = linkOf(connection);
          asio::post(server.io_context_, [&server, &link, text] { server.receive(link, text); });
        })
        .onerror([&server](crow::websocket::connection& connection, const std::string& error) {
          Link& link = linkOf(connection);
          asio::post(server.io_context_, [&link, error] { LinkServer::fail(link, error); });
        })
        .onclose([&server](crow::websocket::connection& connection, const std::string& reason, std::uint16_t code) {
          Link& link = linkOf(connection);
          link.socket.closed();
          asio::post(server.io_context_, [&server, &link, reason, code] {
            if (code != crow::websocket::CloseStatusCode::NormalClosure) {
              LinkServer::fail(link, "the connection was closed with code " + std::to_string(code) + ": " + reason);
            }
            server.leave_fn_(link.phone);
          });
        });

    CROW_WEBSOCKET_ROUTE(app_, "/clock")
        .max_payload(MAX_TEXT_BYTES)
        .onaccept([this](const crow::request& request, void** userdata) {
          const char* player = request.url_params.get("player");
          if (player == nullptr) {
            return false;
          }
          *userdata = clock_connections_.emplace_back(std::make_unique<ClockConnection>(player)).get();
          return true;
        })
        .onopen([&server](crow::websocket::connection& connection) {
          ClockConnection& clock_connection = clockConnectionOf(connection);
          clock_connection.socket.opened(connection);
          asio::post(server.io_context_, [&server, &clock_connection] { server.attach(clock_connection); });
        })
        .onmessage([&server](crow::websocket::connection& connection, const std::string& text, bool /* is_binary */) {
          // Read here, as the time the answer waits for the io_context's thread is no part of its way
          const std::chrono::milliseconds arrived_at = server.clock_.at(std::chrono::steady_clock::now());
          ClockConnection& clock_connection = clockConnectionOf(connection);
          asio::post(server.io_context_, [&clock_connection, text, arrived_at] {
            LinkServer::receiveAnswer(clock_connection, text, arrived_at);
          });
        })
        .onclose([&server](crow::websocket::connection& connection, const std::string& reason, std::uint16_t code) {
          ClockConnection& clock_connection = clockConnectionOf(connection);
          clock_connection.socket.closed();
          asio::post(server.io_context_, [&clock_connection, reason, code] {
            if (clock_connection.link != nullptr && !clock_connection.link->clock_probe_log.failure) {
              clock_connection.link->clock_probe_log.failure =
                  "the clock connection was closed with code " + std::to_string(code) + ": " + reason;
            }
          });
        });

    if (page_directory) {
      auto respond_with_index_fn = [directory = *page_directory](const crow::request& /* request */,
                                                                 crow::response& response) {
        respondWithPageFile(directory, "index.html", response);
      };
      auto respond_with_file_fn = [directory = *page_directory](
                                      const crow::request& /* request */, crow::response& response, std::string path) {
        respondWithPageFile(directory, std::move(path), response);
      };
      CROW_ROUTE(app_, "/")(respond_with_index_fn);
      CROW_ROUTE(app_, "/<path>")(respond_with_file_fn);
    }

    // Two threads are the library's fewest: one accepts, one serves every connection. With several serving, the library
    // races with itself when phones connect at the same time.
    running_ =
        app_.bindaddr(endpoint.address).port(endpoint.port).concurrency(2).websocket_tcp_nodelay(true).run_async();
    waitUntilRunningOrEnded();
    if (!app_.is_bound()) {
      throw std::runtime_error{"the link server cannot accept connections"};
    }
    port_ = app_.port();
  }

  ~WebSockets() {
    try {
      stop();
      // NOLINTNEXTLINE(bugprone-empty-catch): a destructor has no caller to report a failed stop to
    } catch (const std::exception&) {
    }
  }

  WebSockets(const WebSockets&) = delete;
  WebSockets& operator=(const WebSockets&) = delete;

  std::uint16_t port() const { return port_; }

  void stop() {
    if (running_.valid()) {
      waitUntilRunningOrEnded();
      app_.stop();
      running_.get();
    }
  }

 private:
  // Wait until the library accepts connections or gave up. Its own wait may end before it does either, and a stop that
  // comes before it accepts connections has no effect.
  void waitUntilRunningOrEnded() {
    while (!app_.is_bound() && running_.wait_for(std::chrono::milliseconds{1}) != std::future_status::ready) {
    }
  }

  static Link& linkOf(crow::websocket::connection& connection) { return *static_cast<Link*>(connection.userdata()); }

  static ClockConnection& clockConnectionOf(crow::websocket::connection& connection) {
    return *static_cast<ClockConnection*>(connection.userdata());
  }

  // Every connection so far, as the handlers posted for one may run after it closed. Added to by the library's one
  // serving thread only.
  std::vector<std::unique_ptr<Link>> links_;
  std::vector<std::unique_ptr<ClockConnection>> clock_connections_;
  crow::SimpleApp app_;
  std::future<void> running_;
  std::uint16_t port_{0};
};

LinkServer::LinkServer(asio::io_context& io_context,
                       GameClock clock,
                       const ListenEndpoint& endpoint,
                       const std::optional<std::filesystem::path>& page_directory,
                       JoinFn join_fn,
                       ReceiveFn receive_fn,
                       LeaveFn leave_fn)
    : io_context_{io_context},
      clock_{std::move(clock)},
      join_fn_{std::move(join_fn)},
      receive_fn_{std::move(receive_fn)},
      leave_fn_{std::move(leave_fn)},
      clock_probe_timer_{io_context},
      web_sockets_{std::make_unique<WebSockets>(*this, endpoint, page_directory)} {
  waitToProbeClocks();
}

LinkServer::~LinkServer() = default;

std::uint16_t LinkServer::port() const { return web_sockets_->port(); }

void LinkServer::send(const PlayerId& player, const HostToPhoneMessage& message) {
  const auto joined = joined_links_.find(player);
  if (joined == joined_links_.end()) {
    return;
  }
  Link& link = *joined->second;
  std::string text = encode(message);
  link.log.sent.push_back(LoggedText{text, clock_.at(std::chrono::steady_clock::now())});
  if (link.log.failure) {
    return;
  }
  if (!link.socket.sendText(std::move(text))) {
    fail(link, "a message was sent without a connection");
  }
}

void LinkServer::stop() {
  stopped_ = true;
  web_sockets_->stop();
}

std::map<PlayerId, PhoneLog> LinkServer::logs() const {
  std::map<PlayerId, PhoneLog> logs;
  for (const auto& [player, link] : joined_links_) {
    logs.emplace(player, PhoneLog{link->phone, link->log, link->clock_probe_log});
  }
  return logs;
}

void LinkServer::askToJoin(Link& link) {
  if (!join_fn_(link.phone, link.player)) {
    link.socket.close("the join was refused", JOIN_REFUSED_CLOSE_CODE);
    return;
  }
  link.joined = true;
  joined_links_[link.player] = &link;
}

void LinkServer::receive(Link& link, const std::string& text) {
  if (!link.joined || link.log.failure) {
    return;
  }
  link.log.received.push_back(LoggedText{text, clock_.at(std::chrono::steady_clock::now())});
  const std::variant<PhoneToHostMessage, DecodingError> decoded = decodePhoneToHost(text);
  if (const auto* error = std::get_if<DecodingError>(&decoded)) {
    fail(link, "received no message: " + error->reason);
    return;
  }
  const auto& message = std::get<PhoneToHostMessage>(decoded);
  if (playerOf(message) != link.player) {
    fail(link, "received a message that names " + playerOf(message));
    return;
  }
  receive_fn_(message);
}

void LinkServer::fail(Link& link, const std::string& reason) {
  if (!link.log.failure) {
    link.log.failure = reason;
  }
  link.socket.close("the link failed", crow::websocket::CloseStatusCode::PolicyViolated);
}

void LinkServer::waitToProbeClocks() {
  if (stopped_) {
    return;
  }
  clock_probe_timer_.expires_after(CLOCK_PROBE_INTERVAL);
  clock_probe_timer_.async_wait([this](const asio::error_code& error) {
    if (error) {
      return;
    }
    for (const auto& [player, link] : joined_links_) {
      probe(*link);
    }
    waitToProbeClocks();
  });
}

void LinkServer::attach(ClockConnection& clock_connection) {
  const auto joined = joined_links_.find(clock_connection.player);
  if (joined == joined_links_.end() || joined->second->clock_connection != nullptr) {
    clock_connection.socket.close("no phone to probe", crow::websocket::CloseStatusCode::PolicyViolated);
    return;
  }
  Link& link = *joined->second;
  link.clock_connection = &clock_connection;
  clock_connection.link = &link;
  probe(link);
}

void LinkServer::probe(Link& link) {
  if (link.clock_connection != nullptr && !link.clock_probe_log.failure) {
    // Read last, so that the probe tells the time it left as closely as it can
    link.clock_connection->socket.sendText(encodeClockProbe(clock_.at(std::chrono::steady_clock::now())));
  }
}

void LinkServer::receiveAnswer(ClockConnection& clock_connection,
                               const std::string& text,
                               std::chrono::milliseconds arrived_at) {
  if (clock_connection.link == nullptr || clock_connection.link->clock_probe_log.failure) {
    return;
  }
  ClockProbeLog& log = clock_connection.link->clock_probe_log;
  const std::variant<ClockProbeAnswer, DecodingError> decoded = decodeClockProbeAnswer(text);
  if (const auto* error = std::get_if<DecodingError>(&decoded)) {
    log.failure = "received no answer to a probe: " + error->reason;
    clock_connection.socket.close("no answer to a probe", crow::websocket::CloseStatusCode::PolicyViolated);
    return;
  }
  log.measured_offsets.push_back(measuredOffsetOf(std::get<ClockProbeAnswer>(decoded), arrived_at));
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

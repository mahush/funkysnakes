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

struct LinkServer::Link {
  explicit Link(PlayerId player_of_phone) : player{std::move(player_of_phone)} {}

  const PlayerId player;
  bool taken{false};  // Whether a phone claimed the link; used by the WebSocket library's thread only

  // The phone's connection while there is one; set by the WebSocket library's thread, which destroys the connection
  // only after it cleared it here
  std::mutex connection_mutex;
  crow::websocket::connection* connection{nullptr};

  // Used by the thread that runs the io_context only
  bool connected_once{false};
  LinkEndLog log;
};

struct LinkServer::ClockConnection {
  bool taken{false};  // Whether a phone claimed the clock connection; used by the WebSocket library's thread only

  // The phone's connection while there is one; set by the WebSocket library's thread, which destroys the connection
  // only after it cleared it here
  std::mutex connection_mutex;
  crow::websocket::connection* connection{nullptr};

  ClockProbeLog log;  // Used by the thread that runs the io_context only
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
        .onaccept([&server](const crow::request& request, void** userdata) {
          const char* player = request.url_params.get("player");
          const auto link = player != nullptr ? server.links_.find(player) : server.links_.end();
          if (link == server.links_.end() || link->second->taken) {
            return false;
          }
          link->second->taken = true;
          *userdata = link->second.get();
          return true;
        })
        .onopen([&server](crow::websocket::connection& connection) {
          Link& link = linkOf(connection);
          {
            const std::scoped_lock lock{link.connection_mutex};
            link.connection = &connection;
          }
          asio::post(server.io_context_, [&link] {
            link.connected_once = true;
            if (link.log.failure) {
              closeFailed(link);
            }
          });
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
          {
            const std::scoped_lock lock{link.connection_mutex};
            link.connection = nullptr;
          }
          if (code != crow::websocket::CloseStatusCode::NormalClosure) {
            asio::post(server.io_context_, [&link, reason, code] {
              LinkServer::fail(link, "the connection was closed with code " + std::to_string(code) + ": " + reason);
            });
          }
        });

    CROW_WEBSOCKET_ROUTE(app_, "/clock")
        .max_payload(MAX_TEXT_BYTES)
        .onaccept([&server](const crow::request& request, void** userdata) {
          const char* player = request.url_params.get("player");
          const auto clock_connection =
              player != nullptr ? server.clock_connections_.find(player) : server.clock_connections_.end();
          if (clock_connection == server.clock_connections_.end() || clock_connection->second->taken) {
            return false;
          }
          clock_connection->second->taken = true;
          *userdata = clock_connection->second.get();
          return true;
        })
        .onopen([&server](crow::websocket::connection& connection) {
          ClockConnection& clock_connection = clockConnectionOf(connection);
          {
            const std::scoped_lock lock{clock_connection.connection_mutex};
            clock_connection.connection = &connection;
          }
          asio::post(server.io_context_, [&server, &clock_connection] { server.probe(clock_connection); });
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
          {
            const std::scoped_lock lock{clock_connection.connection_mutex};
            clock_connection.connection = nullptr;
          }
          asio::post(server.io_context_, [&clock_connection, reason, code] {
            if (!clock_connection.log.failure) {
              clock_connection.log.failure =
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

  crow::SimpleApp app_;
  std::future<void> running_;
  std::uint16_t port_{0};
};

LinkServer::LinkServer(asio::io_context& io_context,
                       GameClock clock,
                       const ListenEndpoint& endpoint,
                       const std::optional<std::filesystem::path>& page_directory,
                       const std::vector<PlayerId>& players,
                       ReceiveFn receive_fn)
    : io_context_{io_context},
      clock_{std::move(clock)},
      receive_fn_{std::move(receive_fn)},
      clock_probe_timer_{io_context} {
  for (const PlayerId& player : players) {
    links_.emplace(player, std::make_unique<Link>(player));
    clock_connections_.emplace(player, std::make_unique<ClockConnection>());
  }
  web_sockets_ = std::make_unique<WebSockets>(*this, endpoint, page_directory);
  waitToProbeClocks();
}

LinkServer::~LinkServer() = default;

std::uint16_t LinkServer::port() const { return web_sockets_->port(); }

bool LinkServer::everyPhoneConnected() const {
  return std::all_of(links_.begin(), links_.end(), [](const auto& link) { return link.second->connected_once; });
}

std::vector<PlayerId> LinkServer::playersWhosePhoneConnected() const {
  std::vector<PlayerId> players;
  for (const auto& [player, link] : links_) {
    if (link->connected_once) {
      players.push_back(player);
    }
  }
  return players;
}

void LinkServer::send(const PlayerId& player, const HostToPhoneMessage& message) {
  Link& link = *links_.at(player);
  std::string text = encode(message);
  link.log.sent.push_back(LoggedText{text, clock_.at(std::chrono::steady_clock::now())});
  if (link.log.failure) {
    return;
  }
  {
    const std::scoped_lock lock{link.connection_mutex};
    if (link.connection != nullptr) {
      link.connection->send_text(std::move(text));
      return;
    }
  }
  fail(link, "a message was sent without a connection");
}

void LinkServer::stop() {
  stopped_ = true;
  web_sockets_->stop();
}

std::map<PlayerId, LinkEndLog> LinkServer::logs() const {
  std::map<PlayerId, LinkEndLog> logs;
  for (const auto& [player, link] : links_) {
    logs.emplace(player, link->log);
  }
  return logs;
}

std::map<PlayerId, ClockProbeLog> LinkServer::clockProbeLogs() const {
  std::map<PlayerId, ClockProbeLog> logs;
  for (const auto& [player, clock_connection] : clock_connections_) {
    logs.emplace(player, clock_connection->log);
  }
  return logs;
}

void LinkServer::receive(Link& link, const std::string& text) {
  if (link.log.failure) {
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
  closeFailed(link);
}

void LinkServer::closeFailed(Link& link) {
  const std::scoped_lock lock{link.connection_mutex};
  if (link.connection != nullptr) {
    link.connection->close("the link failed", crow::websocket::CloseStatusCode::PolicyViolated);
  }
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
    for (auto& [player, clock_connection] : clock_connections_) {
      probe(*clock_connection);
    }
    waitToProbeClocks();
  });
}

void LinkServer::probe(ClockConnection& clock_connection) {
  if (clock_connection.log.failure) {
    return;
  }
  const std::scoped_lock lock{clock_connection.connection_mutex};
  if (clock_connection.connection != nullptr) {
    // Read last, so that the probe tells the time it left as closely as it can
    clock_connection.connection->send_text(encodeClockProbe(clock_.at(std::chrono::steady_clock::now())));
  }
}

void LinkServer::receiveAnswer(ClockConnection& clock_connection,
                               const std::string& text,
                               std::chrono::milliseconds arrived_at) {
  if (clock_connection.log.failure) {
    return;
  }
  const std::variant<ClockProbeAnswer, DecodingError> decoded = decodeClockProbeAnswer(text);
  if (const auto* error = std::get_if<DecodingError>(&decoded)) {
    clock_connection.log.failure = "received no answer to a probe: " + error->reason;
    const std::scoped_lock lock{clock_connection.connection_mutex};
    if (clock_connection.connection != nullptr) {
      clock_connection.connection->close("no answer to a probe", crow::websocket::CloseStatusCode::PolicyViolated);
    }
    return;
  }
  clock_connection.log.measured_offsets.push_back(measuredOffsetOf(std::get<ClockProbeAnswer>(decoded), arrived_at));
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

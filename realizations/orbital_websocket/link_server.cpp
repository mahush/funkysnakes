#include "orbital_websocket/link_server.hpp"

#include <crow.h>

#include <algorithm>
#include <filesystem>
#include <future>
#include <mutex>
#include <optional>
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
  if (error || !liesInside(file, directory)) {
    response.code = 404;
  } else {
    response.set_static_file_info_unsafe(file.string(), contentTypeOf(path));
  }
  response.end();
}

}  // namespace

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
          auto link = player != nullptr ? server.links_.find(player) : server.links_.end();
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
            const std::lock_guard<std::mutex> lock{link.connection_mutex};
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
          asio::post(server.io_context_, [&server, &link, error] { server.fail(link, error); });
        })
        .onclose([&server](crow::websocket::connection& connection, const std::string& reason, std::uint16_t code) {
          Link& link = linkOf(connection);
          {
            const std::lock_guard<std::mutex> lock{link.connection_mutex};
            link.connection = nullptr;
          }
          if (code != crow::websocket::CloseStatusCode::NormalClosure) {
            asio::post(server.io_context_, [&server, &link, reason, code] {
              server.fail(link, "the connection was closed with code " + std::to_string(code) + ": " + reason);
            });
          }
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

  ~WebSockets() { stop(); }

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

  crow::SimpleApp app_;
  std::future<void> running_;
  std::uint16_t port_{0};
};

LinkServer::LinkServer(asio::io_context& io_context,
                       const GameClock& clock,
                       const ListenEndpoint& endpoint,
                       const std::optional<std::filesystem::path>& page_directory,
                       const std::vector<PlayerId>& players,
                       ReceiveFn receive_fn)
    : io_context_{io_context}, clock_{clock}, receive_fn_{std::move(receive_fn)} {
  for (const PlayerId& player : players) {
    links_.emplace(player, std::make_unique<Link>(player));
  }
  web_sockets_ = std::make_unique<WebSockets>(*this, endpoint, page_directory);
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
    const std::lock_guard<std::mutex> lock{link.connection_mutex};
    if (link.connection != nullptr) {
      link.connection->send_text(std::move(text));
      return;
    }
  }
  fail(link, "a message was sent without a connection");
}

void LinkServer::stop() { web_sockets_->stop(); }

std::map<PlayerId, LinkEndLog> LinkServer::logs() const {
  std::map<PlayerId, LinkEndLog> logs;
  for (const auto& [player, link] : links_) {
    logs.emplace(player, link->log);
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
  const std::lock_guard<std::mutex> lock{link.connection_mutex};
  if (link.connection != nullptr) {
    link.connection->close("the link failed", crow::websocket::CloseStatusCode::PolicyViolated);
  }
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

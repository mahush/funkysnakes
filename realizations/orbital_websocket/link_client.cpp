#include "orbital_websocket/link_client.hpp"

#include <ixwebsocket/IXWebSocket.h>

#include <chrono>
#include <thread>
#include <utility>
#include <variant>

namespace snake {
namespace orbital {
namespace websocket {

namespace {

// Close codes of the WebSocket protocol
constexpr std::uint16_t NORMAL_CLOSURE{1000};
constexpr std::uint16_t POLICY_VIOLATED{1008};

// The address of the player's link on a host of this machine; a player's name holds no character that is special in a
// query but the space
std::string addressOf(std::uint16_t port, const PlayerId& player) {
  std::string address = "ws://127.0.0.1:" + std::to_string(port) + "/link?player=";
  for (const char character : player) {
    address += character == ' ' ? std::string{"%20"} : std::string{character};
  }
  return address;
}

}  // namespace

// The WebSocket library: holds the connection and posts what happens on it to the io_context
class LinkClient::WebSocket {
 public:
  WebSocket(LinkClient& client, const std::string& address, std::chrono::milliseconds first_message_delay)
      : pending_delay_{first_message_delay} {
    socket_.setUrl(address);
    socket_.setMaxMessageSize(MAX_TEXT_BYTES);
    socket_.disableAutomaticReconnection();
    socket_.setOnMessageCallback([this, &client](const ix::WebSocketMessagePtr& message) {
      switch (message->type) {
        case ix::WebSocketMessageType::Open:
          asio::post(client.io_context_, [this, &client] {
            client.connected_ = true;
            if (client.log_.failure) {
              close();
            }
          });
          break;
        case ix::WebSocketMessageType::Message:
          // Holds up the library's thread, so later messages keep their place behind this one
          std::this_thread::sleep_for(std::exchange(pending_delay_, std::chrono::milliseconds{0}));
          asio::post(client.io_context_, [&client, text = message->str] { client.receive(text); });
          break;
        case ix::WebSocketMessageType::Error:
          asio::post(client.io_context_, [&client, error = message->errorInfo.reason] { client.fail(error); });
          break;
        case ix::WebSocketMessageType::Close:
          if (message->closeInfo.code != NORMAL_CLOSURE) {
            asio::post(client.io_context_, [&client, close = message->closeInfo] {
              client.fail("the connection was closed with code " + std::to_string(close.code) + ": " + close.reason);
            });
          }
          break;
        default:
          break;
      }
    });
    socket_.start();
  }

  // Returns whether the library took the text; without a connection it does not
  bool send(const std::string& text) { return socket_.sendText(text).success; }

  void close() { socket_.close(POLICY_VIOLATED, "the link failed"); }

  // Closes the connection and waits until the library's thread ended
  void stop() { socket_.stop(); }

 private:
  std::chrono::milliseconds pending_delay_;  // Of the next message; used by the library's thread only
  ix::WebSocket socket_;
};

LinkClient::LinkClient(asio::io_context& io_context,
                       GameClock clock,
                       std::uint16_t port,
                       const PlayerId& player,
                       ReceiveFn receive_fn,
                       std::chrono::milliseconds first_message_delay)
    : io_context_{io_context},
      clock_{std::move(clock)},
      receive_fn_{std::move(receive_fn)},
      web_socket_{std::make_unique<WebSocket>(*this, addressOf(port, player), first_message_delay)} {}

LinkClient::~LinkClient() { stop(); }

bool LinkClient::connected() const { return connected_; }

void LinkClient::send(const PhoneToHostMessage& message) {
  const std::string text = encode(message);
  log_.sent.push_back(LoggedText{text, clock_.at(std::chrono::steady_clock::now())});
  if (!log_.failure && !web_socket_->send(text)) {
    fail("the WebSocket library refused a message to send, as it does without a connection");
  }
}

void LinkClient::stop() { web_socket_->stop(); }

const LinkEndLog& LinkClient::log() const { return log_; }

void LinkClient::receive(const std::string& text) {
  if (log_.failure) {
    return;
  }
  log_.received.push_back(LoggedText{text, clock_.at(std::chrono::steady_clock::now())});
  const std::variant<HostToPhoneMessage, DecodingError> decoded = decodeHostToPhone(text);
  if (const auto* error = std::get_if<DecodingError>(&decoded)) {
    fail("received no message: " + error->reason);
    return;
  }
  receive_fn_(std::get<HostToPhoneMessage>(decoded));
}

void LinkClient::fail(const std::string& reason) {
  if (!log_.failure) {
    log_.failure = reason;
    web_socket_->close();
  }
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

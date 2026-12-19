#pragma once

#include <asio.hpp>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "domain/common/players.hpp"
#include "orbital_websocket/game_clock.hpp"
#include "orbital_websocket/link_end_log.hpp"
#include "orbital_websocket/link_message_codec.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * Link client - a C++ phone's end of its placement link, over WebSocket; the counterpart of the link server
 *
 * Platform code without meaning, for tests: the phones of the product are browsers. It connects once and never again,
 * as messages lost with a connection are not sent again.
 *
 * A text that is no message is never skipped, as that would break the Link Delivery Guarantee: the link fails, which is
 * logged with the reason, its connection is closed and nothing that arrives on it afterwards is handed on.
 *
 * The WebSocket library's thread only hands over what arrived; everything else happens on the one thread that runs the
 * io_context, the calls included unless stated otherwise. The client must not be destroyed while its io_context may
 * still run handlers.
 */
class LinkClient {
 public:
  // Called with each message the host sent
  using ReceiveFn = std::function<void(const HostToPhoneMessage&)>;

  /**
   * @brief Connect to a host on this machine from now on
   *
   * @param io_context Runs whatever follows from a message of the host; must outlive the client
   * @param clock Host game clock, for the log
   * @param port The port of the host's link server
   * @param player The player whose phone this is
   * @param receive_fn Called with each message, in the order the host sent them
   * @param first_message_delay A fault of the link, for showing that a test reveals a late message: the host's first
   *                            message, and what follows it, is held up this long; zero for a working link
   */
  LinkClient(asio::io_context& io_context,
             const GameClock& clock,
             std::uint16_t port,
             const PlayerId& player,
             ReceiveFn receive_fn,
             std::chrono::milliseconds first_message_delay = std::chrono::milliseconds{0});
  ~LinkClient();

  // The WebSocket library's callback refers to it: neither copied nor moved
  LinkClient(const LinkClient&) = delete;
  LinkClient& operator=(const LinkClient&) = delete;
  LinkClient(LinkClient&&) = delete;
  LinkClient& operator=(LinkClient&&) = delete;

  /**
   * @brief Whether the connection was established, also if it ended since; a message sent before is lost
   */
  bool connected() const;

  /**
   * @brief Send a message to the host; without a connection, the message is logged and lost
   */
  void send(const PhoneToHostMessage& message);

  /**
   * @brief End the connection; called from any thread but the one that runs the io_context
   *
   * No handler is added to the io_context afterwards.
   */
  void stop();

  /**
   * @brief What happened at this end of the link
   */
  const LinkEndLog& log() const;

 private:
  class WebSocket;

  // A text arrived
  void receive(const std::string& text);

  // The link failed: log why, close the connection
  void fail(const std::string& reason);

  asio::io_context& io_context_;
  const GameClock clock_;
  const ReceiveFn receive_fn_;
  bool connected_{false};
  LinkEndLog log_;
  std::unique_ptr<WebSocket> web_socket_;  // Hides the WebSocket library
};

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

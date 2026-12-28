#pragma once

#include <asio.hpp>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domain/common/players.hpp"
#include "orbital_websocket/clock_probe.hpp"
#include "orbital_websocket/game_clock.hpp"
#include "orbital_websocket/link_end_log.hpp"
#include "orbital_websocket/link_message_codec.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * @brief Where a server accepts connections
 */
struct ListenEndpoint {
  std::string address{"127.0.0.1"};  // IPv4 address of this machine to accept on; "0.0.0.0" accepts on every one
  std::uint16_t port{0};             // Zero takes a free port
};

/**
 * @brief How often the link server probes the clocks of all phones; a phone is probed when its clock connection opens,
 *        too
 */
constexpr std::chrono::milliseconds CLOCK_PROBE_INTERVAL{2000};

/**
 * Link server - the host's ends of the placement links, one per player, over WebSocket
 *
 * Platform code without meaning. A phone connects to ws://<host>:<port>/link?player=<player>, so the connection tells
 * whose phone is at the other end. Each player's phone connects once: a second connection for a player, and one for
 * anyone else, is refused.
 *
 * On the same port it serves the files of a page directory over HTTP, so that a page loaded from it connects back to
 * where it came from: http://<host>:<port>/ gives index.html, and every other path the file of that path, or not found.
 * It serves only the kinds of files a browser loads for a page (HTML, JavaScript, WebAssembly, CSS and images), and
 * none in node_modules or in a hidden directory, so that sources, tests and installed packages beside the page stay
 * unseen.
 *
 * Each message is one text of the link message codec. The WebSocket carries the texts of a connection completely and in
 * order, which keeps the Link Delivery Guarantee as long as the connection lasts. A connection that ends takes the
 * messages still on their way with it, and they are not sent again.
 *
 * A text that is no message, a message that names another player than the connection's, a text longer than the codec
 * admits, or a message to send while there is no connection is never skipped, as that would break the Link Delivery
 * Guarantee: the link fails, which is logged with the first reason. Its connection is closed, also one that opens only
 * afterwards, and from then on nothing is sent on it and nothing that arrives on it is handed on.
 *
 * On the same port again, a phone connects to ws://<host>:<port>/clock?player=<player> to have its clock probed
 * (clock_probe.hpp): when the connection opens, and while it lasts at every tick of one timer for all phones, every
 * CLOCK_PROBE_INTERVAL; the second probe thus comes up to one interval after the first. Each player's
 * phone connects there once too. The clock connection is apart from the link: the probes are not link messages, and
 * what happens on it does not touch the link. A text that is no answer to a probe closes it and ends the probing, as
 * does a close by the phone; the clock connection is not opened again, so the phone is probed no more.
 *
 * The WebSocket library's threads only hand over what arrived, an answer to a probe with the host game clock at its
 * arrival; everything else happens on the one thread that runs the io_context, the calls included unless stated
 * otherwise. The server must not be destroyed while its io_context may
 * still run handlers.
 */
class LinkServer {
 public:
  // Called with each message a phone sent
  using ReceiveFn = std::function<void(const PhoneToHostMessage&)>;

  /**
   * @brief Accept connections at the endpoint from now on
   *
   * @param io_context Runs whatever follows from a phone's connection or message; must outlive the server
   * @param clock Host game clock, for the logs and the clock probes
   * @param endpoint Where phones connect
   * @param page_directory Directory of the page files to serve; empty serves none
   * @param players The players whose phones may connect
   * @param receive_fn Called with each message, per phone in the order it sent them
   * @throws std::runtime_error if the server cannot accept connections
   */
  LinkServer(asio::io_context& io_context,
             GameClock clock,
             const ListenEndpoint& endpoint,
             const std::optional<std::filesystem::path>& page_directory,
             const std::vector<PlayerId>& players,
             ReceiveFn receive_fn);
  ~LinkServer();

  // The WebSocket library's callbacks refer to it: neither copied nor moved
  LinkServer(const LinkServer&) = delete;
  LinkServer& operator=(const LinkServer&) = delete;
  LinkServer(LinkServer&&) = delete;
  LinkServer& operator=(LinkServer&&) = delete;

  /**
   * @brief The port phones connect to; may be called from any thread
   */
  std::uint16_t port() const;

  /**
   * @brief Whether every player's phone has connected, also if its connection ended since
   */
  bool everyPhoneConnected() const;

  /**
   * @brief The players whose phone has connected, also if its connection ended since, in player order
   */
  std::vector<PlayerId> playersWhosePhoneConnected() const;

  /**
   * @brief Send a message to a player's phone; without a connection to it, the link fails
   *
   * The message is logged as sent in any case, so that the log shows what a failed link lost.
   *
   * @param player One of the players given at construction
   */
  void send(const PlayerId& player, const HostToPhoneMessage& message);

  /**
   * @brief End all connections and accept no more; called from any thread but the one that runs the io_context
   *
   * No handler is added to the io_context afterwards.
   */
  void stop();

  /**
   * @brief What happened at the host's end of each player's link
   */
  std::map<PlayerId, LinkEndLog> logs() const;

  /**
   * @brief What the host measured so far from the answers of each player's phone to its clock probes
   */
  std::map<PlayerId, ClockProbeLog> clockProbeLogs() const;

 private:
  struct Link;
  struct ClockConnection;
  class WebSockets;

  // A text arrived on a link
  void receive(Link& link, const std::string& text);

  // The link failed: log why, close its connection
  static void fail(Link& link, const std::string& reason);

  // Close the connection of a link that failed, if there is one
  static void closeFailed(Link& link);

  // Probe the clocks of the phones at every interval, until stopped
  void waitToProbeClocks();

  // Send a probe on a clock connection, if it is open and has not failed
  void probe(ClockConnection& clock_connection);

  // An answer to a probe arrived on a clock connection when the host game clock read arrived_at
  static void receiveAnswer(ClockConnection& clock_connection,
                            const std::string& text,
                            std::chrono::milliseconds arrived_at);

  asio::io_context& io_context_;
  const GameClock clock_;
  const ReceiveFn receive_fn_;
  std::map<PlayerId, std::unique_ptr<Link>> links_;
  std::map<PlayerId, std::unique_ptr<ClockConnection>> clock_connections_;
  asio::steady_timer clock_probe_timer_;
  std::atomic<bool> stopped_{false};         // Keeps the probe timer from waiting again once stopped
  std::unique_ptr<WebSockets> web_sockets_;  // Hides the WebSocket library; its callbacks refer to the links
};

/**
 * @brief Pass every line the WebSocket library logs, its warnings and errors, to a function instead of the terminal
 *
 * Process-wide: call it before any link server is constructed, and keep the function callable while one exists. The
 * function is called on the library's threads.
 *
 * @param log_line_fn Takes one line, which says how severe it is
 */
void routeLibraryLog(std::function<void(const std::string&)> log_line_fn);

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

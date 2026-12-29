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

#include "domain/common/players.hpp"
#include "orbital_websocket/clock_probe.hpp"
#include "orbital_websocket/game_clock.hpp"
#include "orbital_websocket/link_end_log.hpp"
#include "orbital_websocket/link_message_codec.hpp"
#include "platform/orbital/seat_authority.hpp"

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
 * @brief The code the server closes a phone's link with when the phone may not join; the page knows it too
 *        (web/orbital_phone/src/link_close.ts)
 */
constexpr std::uint16_t JOIN_REFUSED_CLOSE_CODE = 4001;

/**
 * @brief What happened between the host and one phone, for diagnosis
 */
struct PhoneLog {
  platform::seat_authority::PhoneId phone;
  LinkEndLog link;
  ClockProbeLog clock_probes;
};

/**
 * Link server - the host's ends of the placement links, one per phone, over WebSocket
 *
 * Platform code without meaning. A phone connects to ws://<host>:<port>/link?player=<player>, so the connection tells
 * which seat the phone wants; every connection is a phone of its own. Once it opened, the server asks whether the phone
 * joins. If not, it closes the connection with JOIN_REFUSED_CLOSE_CODE and hands on nothing that arrived on it. A
 * connection that names no player is refused before it opens.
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
 * Guarantee: the link fails, which is logged with the first reason. Its connection is closed, and from then on nothing
 * is sent on it and nothing that arrives on it is handed on.
 *
 * On the same port again, a phone connects to ws://<host>:<port>/clock?player=<player> to have its clock probed
 * (clock_probe.hpp): when the connection opens, and while it lasts at every tick of one timer for all phones, every
 * CLOCK_PROBE_INTERVAL; the second probe thus comes up to one interval after the first. A phone connects there once,
 * after its link opened. The clock connection is apart from the link: the probes are not link messages, and
 * what happens on it does not touch the link. A text that is no answer to a probe closes it and ends the probing, as
 * does a close by the phone; the clock connection is not opened again, so the phone is probed no more. One for a player
 * whose phone has not joined is closed.
 *
 * The WebSocket library's threads only hand over what arrived, an answer to a probe with the host game clock at its
 * arrival; everything else happens on the one thread that runs the io_context, the calls included unless stated
 * otherwise. The server must not be destroyed while its io_context may
 * still run handlers.
 */
class LinkServer {
 public:
  using PhoneId = platform::seat_authority::PhoneId;

  // Called with each phone whose connection opened and the player it wants to play as; whether the phone joins
  using JoinFn = std::function<bool(PhoneId, const PlayerId&)>;
  // Called with each message a joined phone sent
  using ReceiveFn = std::function<void(const PhoneToHostMessage&)>;
  // Called with each phone whose connection closed, also one that did not join; maybe more than once
  using LeaveFn = std::function<void(PhoneId)>;

  /**
   * @brief Accept connections at the endpoint from now on
   *
   * @param io_context Runs whatever follows from a phone's connection or message; must outlive the server
   * @param clock Host game clock, for the logs and the clock probes
   * @param endpoint Where phones connect
   * @param page_directory Directory of the page files to serve; empty serves none
   * @param join_fn Decides whether a phone joins
   * @param receive_fn Called with each message, per phone in the order it sent them
   * @param leave_fn Called when a phone's connection closed
   * @throws std::runtime_error if the server cannot accept connections
   */
  LinkServer(asio::io_context& io_context,
             GameClock clock,
             const ListenEndpoint& endpoint,
             const std::optional<std::filesystem::path>& page_directory,
             JoinFn join_fn,
             ReceiveFn receive_fn,
             LeaveFn leave_fn);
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
   * @brief Send a message to a player's phone; without a connection to it, the link fails
   *
   * The message is logged as sent in any case, so that the log shows what a failed link lost.
   *
   * Nothing is sent to a player whose phone never joined.
   */
  void send(const PlayerId& player, const HostToPhoneMessage& message);

  /**
   * @brief End all connections and accept no more; called from any thread but the one that runs the io_context
   *
   * No handler is added to the io_context afterwards.
   */
  void stop();

  /**
   * @brief The log of the phone that joined last for each player; a player without one has no entry
   */
  std::map<PlayerId, PhoneLog> logs() const;

 private:
  struct Link;
  struct ClockConnection;
  class WebSockets;

  // Ask whether the phone of a link that opened joins; close the link if not
  void askToJoin(Link& link);

  // A text arrived on a link
  void receive(Link& link, const std::string& text);

  // The link failed: log why, close its connection
  static void fail(Link& link, const std::string& reason);

  // Probe the clocks of the phones at every interval, until stopped
  void waitToProbeClocks();

  // Probe the phone that a clock connection that opened belongs to; close the connection if there is none to probe
  void attach(ClockConnection& clock_connection);

  // Send a probe on the clock connection of a link, if there is one and the probing has not ended
  void probe(Link& link);

  // An answer to a probe arrived on a clock connection when the host game clock read arrived_at
  static void receiveAnswer(ClockConnection& clock_connection,
                            const std::string& text,
                            std::chrono::milliseconds arrived_at);

  asio::io_context& io_context_;
  const GameClock clock_;
  const JoinFn join_fn_;
  const ReceiveFn receive_fn_;
  const LeaveFn leave_fn_;
  std::map<PlayerId, Link*> joined_links_;  // Of the phone that joined last for each player
  asio::steady_timer clock_probe_timer_;
  std::atomic<bool> stopped_{false};         // Keeps the probe timer from waiting again once stopped
  std::unique_ptr<WebSockets> web_sockets_;  // Hides the WebSocket library; holds the links and clock connections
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

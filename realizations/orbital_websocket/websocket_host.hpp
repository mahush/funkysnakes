#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/common/random_source.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/pacing_policy.hpp"
#include "orbital_placements/host_composition.hpp"
#include "orbital_websocket/game_clock.hpp"
#include "orbital_websocket/link_end_log.hpp"
#include "orbital_websocket/link_server.hpp"
#include "orbital_websocket/placement_thread.hpp"
#include "orbital_websocket/step_timer.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * WebSocket host - the host composition in real time, with its links over WebSocket
 *
 * Platform code without meaning. It hands what the phones send to the host composition and what the composition tells
 * the phones to the link server, and runs the due steps whenever the step timer fires, from the t0 the composition told
 * the phones. The composition, the timer and the link ends share one thread of the host's own, on which the shared
 * screen is called too.
 *
 * Its functions are called from any thread but that one. The link to a phone that is not connected when the game starts
 * fails, as the phone misses the start; the game goes on, and that player's snake moves without orders.
 */
class WebSocketHost {
 public:
  /**
   * @brief Accept the phones' connections from now on (LinkServer)
   *
   * @param shared_screen The shared screen; must outlive the host, its callbacks must not throw
   * @param players The players of the game, one phone each
   * @param random_int_fn Random number source the owners draw from
   * @param clock Host game clock, the one the phones read
   * @param endpoint Where phones connect
   * @param page_directory Directory of the page files to serve on the phones' port (LinkServer); empty serves none
   * @param last_step The last step the timer fires for; the round's last one plays the whole game
   * @param step_clock_ahead An integration fault, for showing that a comparison reveals one: the steps read the host
   *                         game clock this much ahead of the clock the game started with; zero in a correct host
   * @throws std::runtime_error if the host cannot accept connections
   */
  WebSocketHost(game_boundary::SharedScreenEndOutbound& shared_screen,
                const std::vector<PlayerId>& players,
                RandomIntGeneratorFn random_int_fn,
                const GameClock& clock,
                const ListenEndpoint& endpoint,
                const std::optional<std::filesystem::path>& page_directory,
                StepId last_step = pacing_policy::LAST_STEP,
                std::chrono::milliseconds step_clock_ahead = std::chrono::milliseconds{0});
  ~WebSocketHost();

  WebSocketHost(const WebSocketHost&) = delete;
  WebSocketHost& operator=(const WebSocketHost&) = delete;

  /**
   * @brief The port phones connect to
   */
  std::uint16_t port() const;

  /**
   * @brief Whether every player's phone has connected
   */
  bool everyPhoneConnected() const;

  /**
   * @brief The players whose phone has connected, also if its connection ended since, in player order
   */
  std::vector<PlayerId> playersWhosePhoneConnected() const;

  /**
   * @brief Host game clock when the game started; empty before
   */
  std::optional<std::chrono::milliseconds> startedAt() const;

  /**
   * @brief What happened so far at the host's end of each player's link
   */
  std::map<PlayerId, LinkEndLog> linkLogs() const;

  /**
   * @brief What the host measured so far from the answers of each player's phone to its clock probes (LinkServer)
   */
  std::map<PlayerId, ClockProbeLog> clockProbeLogs() const;

  /**
   * @brief How late each firing of the step timer was so far, oldest first
   */
  std::vector<FiringLateness> stepLateness() const;

  /**
   * @brief End the connections and the host's thread; no other function is called afterwards
   */
  void stop();

 private:
  class Downlink;

  // The game started: run its steps from t0 on
  void runStepsFrom(std::chrono::milliseconds t0);

  // A phone's message arrived
  void receive(const PhoneToHostMessage& message);

  const GameClock clock_;
  const StepId last_step_;
  mutable PlacementThread thread_;  // Reading what the host holds takes place on it, too
  std::map<PlayerId, std::unique_ptr<Downlink>> downlinks_;
  std::unique_ptr<placements::HostComposition> composition_;
  std::unique_ptr<StepTimer> step_timer_;
  std::unique_ptr<LinkServer> link_server_;
  std::optional<std::chrono::milliseconds> t0_;
};

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

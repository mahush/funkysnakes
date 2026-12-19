#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/pacing_policy.hpp"
#include "orbital_placements/phone_composition.hpp"
#include "orbital_websocket/game_clock.hpp"
#include "orbital_websocket/link_client.hpp"
#include "orbital_websocket/link_end_log.hpp"
#include "orbital_websocket/placement_thread.hpp"
#include "orbital_websocket/step_timer.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * Test phone - the phone composition in real time, with its link over WebSocket; stands in for a player's phone in
 * tests, as the phones of the product are browsers
 *
 * Platform code without meaning. It hands what the host sends to the phone composition and what the composition
 * forwards to the link client, and transmits at the due opportunities whenever the step timer fires, from the t0 the
 * host told. The composition, the timer and the link end share one thread of the phone's own, on which the player's
 * side is called too. It reads the host game clock itself, as it runs on the host's machine.
 *
 * Its functions are called from any thread but that one.
 */
class TestPhone {
 public:
  /**
   * @brief Connect to the host from now on (LinkClient)
   *
   * @param player The player this phone belongs to
   * @param players_side The player's side of what the phone reports; must outlive the phone, its callbacks must not
   *                     throw
   * @param port The host's port
   * @param clock Host game clock
   * @param last_step The last step the timer fires for; the round's last one plays the whole game
   * @param first_message_delay A fault of the link (LinkClient)
   */
  TestPhone(const PlayerId& player,
            game_boundary::PlayersEndOutbound& players_side,
            std::uint16_t port,
            const GameClock& clock,
            StepId last_step = pacing_policy::LAST_STEP,
            std::chrono::milliseconds first_message_delay = std::chrono::milliseconds{0});
  ~TestPhone();

  TestPhone(const TestPhone&) = delete;
  TestPhone& operator=(const TestPhone&) = delete;

  /**
   * @brief Whether the phone's end of the link is connected, so that the player can start the game
   *
   * The host may count the phone as connected a moment earlier.
   */
  bool connected() const;

  /**
   * @brief The player starts the game
   */
  void start(RoundId round);

  /**
   * @brief The player taps a target; the phone submits it at the time it reads itself
   */
  void tap(Point target);

  /**
   * @brief What the phone read the game clock at for each tap so far, oldest first
   */
  std::vector<std::chrono::milliseconds> tapTimes() const;

  /**
   * @brief What happened so far at the phone's end of its link
   */
  LinkEndLog linkLog() const;

  /**
   * @brief How late each firing of the step timer was so far, oldest first
   */
  std::vector<FiringLateness> opportunityLateness() const;

  /**
   * @brief End the connection and the phone's thread; no other function is called afterwards
   */
  void stop();

 private:
  class Uplink;

  // A message of the host arrived
  void receive(const HostToPhoneMessage& message);

  std::chrono::milliseconds now() const;

  const PlayerId player_;
  const GameClock clock_;
  const StepId last_step_;
  mutable PlacementThread thread_;  // Reading what the phone holds takes place on it, too
  std::unique_ptr<Uplink> uplink_;
  std::unique_ptr<placements::PhoneComposition> composition_;
  std::unique_ptr<StepTimer> opportunity_timer_;
  std::unique_ptr<LinkClient> link_client_;
  std::vector<std::chrono::milliseconds> tap_times_;
};

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

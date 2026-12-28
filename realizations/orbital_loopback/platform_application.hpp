#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/common/random_source.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/game_execution_interface.hpp"
#include "orbital_placements/host_composition.hpp"
#include "orbital_placements/phone_composition.hpp"
#include "orbital_placements/placement_link.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * @brief Carries the messages of a Platform Application's placement links; implemented by the platform
 */
class LinkTransport {
 public:
  virtual ~LinkTransport() = default;

  /**
   * @brief Carry a message to the other end of its link, where the platform hands it to PlatformApplication::deliver
   */
  virtual void send(const placements::placement_link::LinkMessage& message) = 0;
};

/**
 * Platform Application of the loopback realization - the host and one phone per player, composed for this topology,
 * with the placement links between them running over a transport the platform supplies
 *
 * A realization-specific composition, not the reference: the Domain Application stays the reference. Platform code
 * without meaning, free of transport, like the compositions it holds. It makes no decision of its own: it hands each
 * call to the composition of its placement, each outgoing link message to the transport, and each delivered message to
 * the composition it is addressed to.
 *
 * Like the Domain Application it has two interfaces, so one driver plays both. A realization on a real platform has no
 * execution interface, as its platform supplies time at each placement; the loopback runs on a simulation of its
 * platform, which supplies time and randomness as a test supplies them to the Domain Application. Of the Domain System
 * Boundary it implements the players' end inbound; each phone reports the players' end to its player's side, and the
 * host the shared screen's end. Through the execution interface whoever runs it supplies the randomness, given at
 * construction, and time passing, which moves the host game clock every placement reads at a boundary interaction and
 * the host reads when a start reaches it. Beside the two, the platform drives its placements: the host's step loop and
 * the phones' opportunity timers, each with the time it reads itself, which need not agree with the host game clock (a
 * platform whose timer misreads the clock is a faulty integration), and the transport, which carries every link
 * message and delivers it back.
 */
class PlatformApplication : public game_boundary::PlayersEndInbound,
                            public game_execution_interface::ExecutionInterface {
 public:
  /**
   * @param phones The players, one phone each: exactly the players of the Board Setup Policy's start layout, so the
   *               players with a phone are the players of the game
   * @param players Each phone's player's side it reports to, and no other; must outlive the application, their
   *                callbacks must not throw
   * @param shared_screen The shared screen the host reports to; must outlive the application, its callbacks must not
   *                      throw
   * @param transport Carries the link messages; must outlive the application
   * @param random_int_fn Random number source the host's owners draw from; the host game clock starts at zero
   * @throws std::invalid_argument if a player is given twice or has no players' side, the phones are not exactly the
   *         players of the start layout, a players' side is for anyone without a phone, or the random number source is
   *         empty
   */
  PlatformApplication(const std::vector<PlayerId>& phones,
                      const game_boundary::PlayersEndOutboundByPlayer& players,
                      game_boundary::SharedScreenEndOutbound& shared_screen,
                      LinkTransport& transport,
                      RandomIntGeneratorFn random_int_fn);
  ~PlatformApplication() override;

  // The compositions refer to each other through the links: neither copied nor moved
  PlatformApplication(const PlatformApplication&) = delete;
  PlatformApplication& operator=(const PlatformApplication&) = delete;
  PlatformApplication(PlatformApplication&&) = delete;
  PlatformApplication& operator=(PlatformApplication&&) = delete;

  /**
   * @brief A player starts the game on their phone (PhoneComposition::start), which forwards the start to the host
   *
   * @throws std::invalid_argument if the starting player has no phone; nothing takes effect
   */
  void start(const game_boundary::Start& start) override;

  /**
   * @brief A player submits a target on their phone at the host game clock (PhoneComposition::submit)
   *
   * @throws std::invalid_argument if the player has no phone; nothing takes effect
   */
  void submit(const game_boundary::Submit& submit) override;

  /**
   * @brief Let game time pass: moves the host game clock, which runs no step and no opportunity by itself
   *
   * @param elapsed Elapsed game time, not negative
   * @throws std::invalid_argument if the elapsed time is negative
   */
  void elapse(const game_execution_interface::TimeElapsed& elapsed) override;

  /**
   * @brief The host runs the steps due by its time (HostComposition::runDueSteps)
   */
  void runDueSteps(std::chrono::milliseconds host_time);

  /**
   * @brief A player's phone transmits at its due opportunities (PhoneComposition::transmitAtDueOpportunities)
   *
   * @param player One of the phones
   * @param host_time The phone's reading of the host game clock
   */
  void transmitAtDueOpportunities(const PlayerId& player, std::chrono::milliseconds host_time);

  /**
   * @brief A link message arrived at its end: the host for a phone's start or record, the phone for the start of the
   *        game, its player's rejected start or the conclusion
   *
   * A start that reaches the host starts the game at the host game clock (HostComposition::start).
   *
   * @param message A message the application sent through the transport
   */
  void deliver(const placements::placement_link::LinkMessage& message);

  /**
   * @brief What the host recorded beside its reports
   */
  const placements::Record& record() const;

 private:
  class Uplink;
  class Downlink;

  // The player's phone; refuses a player without one
  placements::PhoneComposition& phoneOf(const PlayerId& player) const;

  std::map<PlayerId, std::unique_ptr<Uplink>> uplinks_;
  std::map<PlayerId, std::unique_ptr<placements::PhoneComposition>> phones_;
  std::map<PlayerId, std::unique_ptr<Downlink>> downlinks_;
  std::unique_ptr<placements::HostComposition> host_;
  std::chrono::milliseconds host_time_{0};  // Host game clock, moved by elapse
};

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

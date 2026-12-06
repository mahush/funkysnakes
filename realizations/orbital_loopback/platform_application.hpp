#pragma once

#include <chrono>
#include <map>
#include <memory>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/common/random_source.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "orbital_loopback/host_composition.hpp"
#include "orbital_loopback/phone_composition.hpp"
#include "orbital_loopback/placement_link.hpp"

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
  virtual void send(const placement_link::LinkMessage& message) = 0;
};

/**
 * Platform Application of the loopback realization - the host and one phone per player, composed for this topology,
 * with the placement links between them running over a transport the platform supplies
 *
 * A realization-specific composition, not the reference: the Domain Application stays the reference. Platform code
 * without meaning, free of clocks and transport, like the compositions it holds: every call carries the time its
 * placement reads, the platform carries every link message and delivers it back, and the randomness is given at
 * construction. It makes no decision of its own: it hands each call to the composition of its placement, each outgoing
 * link message to the transport, and each delivered message to the composition it is addressed to. Of the Domain System
 * Boundary, each phone reports the players' end to its player's side, and the host the shared screen's end.
 */
class PlatformApplication {
 public:
  /**
   * @param phones The players, one phone each: exactly the players of the Board Setup Policy's start layout, so the
   *               players with a phone are the players of the game
   * @param players Each phone's player's side it reports to; must outlive the application, their callbacks must not
   *                throw
   * @param shared_screen The shared screen the host reports to; must outlive the application, its callbacks must not
   *                      throw
   * @param transport Carries the link messages; must outlive the application
   * @param random_int_fn Random number source the host's owners draw from
   * @throws std::invalid_argument if a player is given twice or has no players' side, the phones are not exactly the
   *         players of the start layout, or the random number source is empty
   */
  PlatformApplication(const std::vector<PlayerId>& phones,
                      const game_boundary::PlayersEndOutboundByPlayer& players,
                      game_boundary::SharedScreenEndOutbound& shared_screen,
                      LinkTransport& transport,
                      RandomIntGeneratorFn random_int_fn);
  ~PlatformApplication();

  // The compositions refer to each other through the links: neither copied nor moved
  PlatformApplication(const PlatformApplication&) = delete;
  PlatformApplication& operator=(const PlatformApplication&) = delete;
  PlatformApplication(PlatformApplication&&) = delete;
  PlatformApplication& operator=(PlatformApplication&&) = delete;

  /**
   * @brief The host begins the game (HostComposition::start)
   */
  void start(const game_boundary::Start& start, std::chrono::milliseconds host_time);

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
   * @brief A player submits a target on their phone (PhoneComposition::submit)
   *
   * @param player One of the phones
   * @param target Board position
   * @param host_time The phone's reading of the host game clock when the player submitted
   * @throws std::invalid_argument if the player has no phone; nothing takes effect
   */
  void submit(const PlayerId& player, Point target, std::chrono::milliseconds host_time);

  /**
   * @brief A link message arrived at its end: the host for a device's record, the phone for the start or conclusion
   *
   * @param message A message the application sent through the transport
   */
  void deliver(const placement_link::LinkMessage& message);

  /**
   * @brief What the host recorded beside its reports
   */
  const Record& record() const;

 private:
  class Uplink;
  class Downlink;

  // The player's phone; refuses a player without one
  PhoneComposition& phoneOf(const PlayerId& player) const;

  std::map<PlayerId, std::unique_ptr<Uplink>> uplinks_;
  std::map<PlayerId, std::unique_ptr<PhoneComposition>> phones_;
  std::map<PlayerId, std::unique_ptr<Downlink>> downlinks_;
  std::unique_ptr<HostComposition> host_;
};

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

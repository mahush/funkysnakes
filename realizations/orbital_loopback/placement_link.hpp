#pragma once

#include <chrono>
#include <functional>
#include <map>
#include <optional>
#include <variant>

#include "domain/common/players.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/round_authority.hpp"

namespace snake {
namespace orbital {
namespace loopback {
namespace placement_link {

/**
 * Placement link between the host and a player's device of the distributed Orbital realization
 *
 * A placement link connects two placements of one realization. It carries what the canonical composition passes
 * directly: the device forwards its player's start and what its player's Order Selection Authority published, and the
 * host tells the device that the game started, with its player's handover prospect then, that its player's start was
 * refused, its player's handover prospect whenever the Round Authority's answer changes, and that the Round Authority
 * concluded the game. It is not a system
 * boundary: both
 * ends belong to the same Domain System, and the players reach the game through the Domain System Boundary only.
 *
 * Platform code without meaning. Every link delivers its messages as their receivers admit them; for the host that is
 * the Phone Fact Reception Authority's admitted input. A transport that resends, for instance after a reconnect, does
 * not do that by itself.
 */

/**
 * @brief The host started the game
 */
struct GameStarted {
  RoundId round;
  std::chrono::milliseconds t0;  // Host game clock when the game started: when the player's start reached the host
  // The device's player's handover prospect at the start (Round Authority); empty if the player has none
  std::optional<round_authority::HandoverProspect> prospect;
};

/**
 * @brief What choosing a successor would earn the device's player now, as the Round Authority answers on the host;
 *        told when the answer changed
 */
struct HandoverProspectUpdated {
  // Empty while the player's snake is not alive (Arena Authority), so the player has no view
  std::optional<round_authority::HandoverProspect> prospect;
};

/**
 * @brief A message on a placement link: one of the facts the link carries, in one direction
 */
struct LinkMessage {
  enum class Direction { TO_HOST, TO_PHONE };

  PlayerId phone;  // The phone at the link's other end
  Direction direction;
  std::variant<game_boundary::Start,
               OrderSubmitted,
               OrderTransmitted,
               GameStarted,
               game_boundary::StartRejected,
               HandoverProspectUpdated,
               round_authority::RoundConcluded>
      message;
};

/**
 * @brief What a player's device sends to the host; implemented by the device's end of its link
 */
class PhoneToHost {
 public:
  virtual ~PhoneToHost() = default;

  /**
   * @brief The device's player starts the game
   */
  virtual void forward(const game_boundary::Start& start) = 0;

  /**
   * @brief A submission record of the device's Order Selection Authority
   */
  virtual void forward(const OrderSubmitted& submitted) = 0;

  /**
   * @brief A transmission record of the device's Order Selection Authority
   */
  virtual void forward(const OrderTransmitted& transmitted) = 0;
};

/**
 * @brief What the host sends to a player's device; implemented by the host's end of its link, which hands it to the
 * device
 */
class HostToPhone {
 public:
  virtual ~HostToPhone() = default;

  /**
   * @brief The host started the game
   */
  virtual void gameStarted(const GameStarted& started) = 0;

  /**
   * @brief The start of the device's player was refused
   */
  virtual void startRejected(const game_boundary::StartRejected& rejected) = 0;

  /**
   * @brief The handover prospect of the device's player changed
   */
  virtual void handoverProspectUpdated(const HandoverProspectUpdated& updated) = 0;

  /**
   * @brief The Round Authority concluded the round
   */
  virtual void concluded(const round_authority::RoundConcluded& concluded) = 0;
};

/**
 * @brief The host's links to the players' devices, one per player
 */
using HostToPhoneByPlayer = std::map<PlayerId, std::reference_wrapper<HostToPhone>>;

}  // namespace placement_link
}  // namespace loopback
}  // namespace orbital
}  // namespace snake

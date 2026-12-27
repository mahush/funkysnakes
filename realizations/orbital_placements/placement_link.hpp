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
namespace placements {
namespace placement_link {

/**
 * Placement link between the host and a player's device of a distributed Orbital realization
 *
 * A placement link connects two placements of one realization. It carries what the canonical composition passes
 * directly: the device forwards its player's start and what its player's Order Selection Authority published, and the
 * host tells the device that the game started, with its player's handover prospect and the food view then, that its
 * player's start was rejected, its player's handover prospect whenever the Round Authority's answer changes, the food
 * view whenever the food the Arena Authority knows by id changes, and that the Round Authority concluded the game. It
 * is not a system boundary: both ends belong to the same Domain System, and the players reach the game through the
 * Domain System Boundary only.
 *
 * Platform code without meaning. Every link, both ways, keeps the Link Delivery Guarantee.
 */

/**
 * @brief The host started the game
 */
struct GameStarted {
  RoundId round;
  std::chrono::milliseconds t0;  // Host game clock when the game started: when the player's start reached the host
  // The device's player's handover prospect from the start on (Round Authority); empty if the player has no snake in
  // the game
  std::optional<game_boundary::HandoverProspectView> prospect;
  game_boundary::FoodView food_view;  // The food by id from the start on (Arena Authority)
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
               game_boundary::HandoverProspectView,
               game_boundary::FoodView,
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
   * @brief The start of the device's player was rejected
   */
  virtual void startRejected(const game_boundary::StartRejected& rejected) = 0;

  /**
   * @brief The handover prospect of the device's player changed, as the Round Authority answers on the host
   */
  virtual void handoverProspectUpdated(const game_boundary::HandoverProspectView& view) = 0;

  /**
   * @brief The food by id changed, as the Arena Authority gives the ids on the host
   */
  virtual void foodViewUpdated(const game_boundary::FoodView& view) = 0;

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
}  // namespace placements
}  // namespace orbital
}  // namespace snake

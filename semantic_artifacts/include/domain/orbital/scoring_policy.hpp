#pragma once

#include <variant>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/arena_events.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"

namespace snake {
namespace orbital {
namespace scoring_policy {

/**
 * Orbital Scoring Policy - decides what arena events and handovers are worth, and when an order's points count
 *
 * It does not apply points to a score (Round Authority) or decide whether an order hands over (Handover Authority).
 *
 * Food and collision values follow classic snake, except for food without an order.
 *
 * @esa role Domain Policy
 */

constexpr int FOOD_POINTS_DURING_ORDER = 10;
constexpr int FOOD_POINTS_NO_ORDER = 5;
static_assert(FOOD_POINTS_DURING_ORDER > FOOD_POINTS_NO_ORDER, "eating during an order risks its points");
constexpr int COLLISION_PENALTY = 10;
constexpr int HANDOVER_BONUS_BASE = 10;
constexpr int HANDOVER_BONUS_CAP = 80;

struct Bank {
  PlayerId player;
  int points;

  bool operator==(const Bank& other) const noexcept { return player == other.player && points == other.points; }
};

struct Hold {
  OrderNumber order;
  PlayerId player;
  int points;

  bool operator==(const Hold& other) const noexcept {
    return order == other.order && player == other.player && points == other.points;
  }
};

using PointEffect = std::variant<Bank, Hold>;

enum class Settlement {
  BANK,
  DROP,
};

std::vector<PointEffect> effectsOf(const ArenaEvent& event);

Settlement settlementOf(EndReason reason);

/**
 * Admitted input: positions from 1.
 */
int handoverBonus(int position_in_chain);

}  // namespace scoring_policy
}  // namespace orbital
}  // namespace snake

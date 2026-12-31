#pragma once

#include <map>
#include <optional>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/game_types.hpp"
#include "domain/orbital/identities.hpp"

namespace snake {
namespace orbital {
namespace food_identity_authority {

/**
 * Orbital Food Identity Authority - owns which food on the board is known by which id, and when an eaten food's id may
 * be given again
 *
 * It does not decide which food is on the board (Arena Authority) or how many ids there are and how long one is blocked
 * (Food Policy).
 *
 * @esa role Domain Authority
 */

class State {
 private:
  std::map<FoodId, Point> position_by_id_;
  std::map<FoodId, StepId> blocked_until_;

  friend State identifyStartFood(const FoodPositions& food);

  friend State observeStep(State state, StepId step, const std::vector<Point>& eaten, const FoodPositions& food);

  friend std::optional<FoodId> idAt(const State& state, Point position);
  friend std::map<FoodId, Point> identifiedFood(const State& state);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

State identifyStartFood(const FoodPositions& food);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * Admitted input: steps up to `INT_MAX - FOOD_ID_BLOCKED_STEPS`; the food after the step, which holds at most one food
 * per cell: every food of the step before that was not eaten, unmoved and in its earlier order, then the food added in
 * the step.
 */
State observeStep(State state, StepId step, const std::vector<Point>& eaten, const FoodPositions& food);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

std::optional<FoodId> idAt(const State& state, Point position);

std::map<FoodId, Point> identifiedFood(const State& state);

}  // namespace food_identity_authority
}  // namespace orbital
}  // namespace snake

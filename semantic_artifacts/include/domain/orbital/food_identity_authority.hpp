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
 * Orbital Food Identity Authority - owns which food on the board is known by which id
 *
 * Owns the ids given to food and when an eaten food's id may be given again. It is nested in the Orbital Arena
 * Authority, which owns the food and passes it every step with the positions eaten in it. It uses the Orbital Food
 * Policy for the number of ids and the reuse gap.
 *
 * Food takes the lowest available id, in the order of the food list; food beyond the available ids has none, and
 * takes one in a later step once an id is available. An id is available while no food holds it and it is not
 * blocked: the id of an eaten food is blocked from the step it was eaten in until the reuse gap later, and is given
 * to no food meanwhile. So an id read while a food held it names that food or none as long as it is used before the
 * reuse gap has passed since the food was eaten; after that the id may name other food. A food keeps its id until it
 * is eaten.
 * Food never moves and a cell holds at most one food, so a position identifies a food.
 *
 * @esa role Domain Authority
 */

/**
 * @brief Food ids owned by the Orbital Food Identity Authority
 *
 * A value that callers store, pass and replace with the results of the transitions below. Its
 * fields are private: the ids are read through the queries and evolve only through the
 * transitions.
 */
class State {
 private:
  std::map<FoodId, Point> position_by_id_;  // Position of the food holding each given id
  std::map<FoodId, StepId> blocked_until_;  // Step from which each blocked id may be given again

  // Construction
  friend State identifyStartFood(const FoodPositions& food);

  // Transitions
  friend State observeStep(State state, StepId step, const std::vector<Point>& eaten, const FoodPositions& food);

  // Queries
  friend std::optional<FoodId> idAt(const State& state, Point position);
  friend std::map<FoodId, Point> identifiedFood(const State& state);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

/**
 * @brief Give ids to the food at start
 *
 * @param food Food on the board, in placement order
 * @return Ids given to the food in order, the lowest first, none beyond the Food Policy's count; a position listed
 *         twice holds one id
 */
State identifyStartFood(const FoodPositions& food);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * @brief Follow one step of the food
 *
 * Ids blocked until the step or an earlier one become available. The ids of the food eaten in the step are freed and
 * blocked until the Food Policy's reuse gap after it; then the food without an id takes the lowest available ids in
 * list order.
 *
 * Any admitted step is accepted as given; it is not checked against the steps observed before, so an earlier step
 * unblocks no id that only a later one would.
 *
 * Admitted input: steps up to `INT_MAX - FOOD_ID_REUSE_GAP`, so that an id is blocked until a valid step; the food
 * after the step holds every food of the step before that was not eaten, in its earlier order, followed by food added
 * in the step. An eaten position without an id frees nothing; a position that holds an id and is neither eaten nor in
 * the food keeps its id.
 *
 * @param state Current ids
 * @param step The step
 * @param eaten Positions of the food eaten in the step
 * @param food Food on the board after the step, in placement order
 * @return Ids after the step
 */
State observeStep(State state, StepId step, const std::vector<Point>& eaten, const FoodPositions& food);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

/**
 * @brief Id of the food at a position
 *
 * @param state Current ids
 * @param position Board position
 * @return The id of the food at the position; nothing if no food there holds one
 */
std::optional<FoodId> idAt(const State& state, Point position);

/**
 * @brief Food known by an id
 *
 * @param state Current ids
 * @return Position of the food holding each given id
 */
std::map<FoodId, Point> identifiedFood(const State& state);

}  // namespace food_identity_authority
}  // namespace orbital
}  // namespace snake

#pragma once

// Mechanics of the Classic Arena Authority: state plumbing that makes no gameplay decision.
// Private to the Authority's implementation; the step sequence, its guards and rules stay in
// classic_arena_authority.cpp.

#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "domain/classic/classic_arena_authority.hpp"
#include "domain/classic/scoring_policy.hpp"
#include "domain/common/game_logic.hpp"
#include "snake/generic_lens.hpp"

namespace snake {
namespace classic_arena_authority {
namespace mechanics {

// ============================================================================
// Arena Lenses
// ============================================================================
// Each lens focuses one game-rule helper on part of the arena state.

template <typename TOpFn>
auto over_steering_authority_state(TOpFn op_fn) {
  return lens(mutate<&State::steering_authority_state>, read<>, std::move(op_fn));
}

template <typename TOpFn>
auto over_steering_authority_state_viewing_snakes(TOpFn op_fn) {
  return lens(mutate<&State::steering_authority_state>, read<&State::snakes>, std::move(op_fn));
}

template <typename TOpFn>
auto over_snakes_viewing_board_and_food(TOpFn op_fn) {
  return lens(mutate<&State::snakes>, read<&State::board, &State::food_positions>, std::move(op_fn));
}

template <typename TOpFn>
auto over_snakes_and_scores(TOpFn op_fn) {
  return lens(mutate<&State::snakes, &State::scores>, read<>, std::move(op_fn));
}

template <typename TOpFn>
auto over_snakes(TOpFn op_fn) {
  return lens(mutate<&State::snakes>, read<>, std::move(op_fn));
}

template <typename TOpFn>
auto over_events(TOpFn op_fn) {
  return lens(mutate<&State::events>, read<>, std::move(op_fn));
}

template <typename TOpFn>
auto over_food_viewing_snakes(TOpFn op_fn) {
  return lens(mutate<&State::food_positions>, read<&State::snakes>, std::move(op_fn));
}

template <typename TOpFn>
auto over_scores_viewing_events(TOpFn op_fn) {
  return lens(mutate<&State::scores>, read<&State::events>, std::move(op_fn));
}

template <typename TOpFn>
auto over_food(TOpFn op_fn) {
  return lens(mutate<&State::food_positions>, read<>, std::move(op_fn));
}

template <typename TOpFn>
auto over_food_viewing_board_and_snakes(TOpFn op_fn) {
  return lens(mutate<&State::food_positions>, read<&State::board, &State::snakes>, std::move(op_fn));
}

// ============================================================================
// Flags and events of the step
// ============================================================================

inline State clearRepositionFlag(State state) {
  state.should_reposition_food = false;
  return state;
}

inline State clearEvents(State state) {
  state.events.clear();
  return state;
}

// Collision events as arena events, in order
inline std::tuple<PerPlayerSnakes, ArenaEvents, std::vector<Point>> handleCollisionsOfStep(PerPlayerSnakes snakes) {
  auto [new_snakes, collision_events, dropped_segments] = handleCollisions(std::move(snakes));
  ArenaEvents events;
  for (const CollisionEvent& event : collision_events) {
    std::visit([&events](const auto& item) { events.push_back(item); }, event);
  }
  return {std::move(new_snakes), std::move(events), std::move(dropped_segments)};
}

// Eating events as arena events, in order
inline std::tuple<FoodPositions, ArenaEvents> handleFoodEatingOfStep(FoodPositions food_positions,
                                                                     const PerPlayerSnakes& snakes) {
  auto [new_food, eating_events] = handleFoodEating(std::move(food_positions), snakes);
  return {std::move(new_food), ArenaEvents{eating_events.begin(), eating_events.end()}};
}

// Adds what a score change names
inline PerPlayerScores applyScoreChange(PerPlayerScores scores, const scoring_policy::ScoreChange& change) {
  scores[change.player] += change.points;
  return scores;
}

// The step's events so far, followed by those a stage reported
inline ArenaEvents appendEvents(ArenaEvents events, const ArenaEvents& more) {
  events.insert(events.end(), more.begin(), more.end());
  return events;
}

// Moves the events a stage reported (pipeline argument 1) into the step's events, forwarding the rest
template <typename... TRest>
auto appendStageEvents(State state, const ArenaEvents& stage_events, TRest&&... rest) {
  State next = over_events(appendEvents)(std::move(state), stage_events);
  if constexpr (sizeof...(TRest) == 0) {
    return next;
  } else {
    return std::make_tuple(std::move(next), std::forward<TRest>(rest)...);
  }
}

}  // namespace mechanics
}  // namespace classic_arena_authority
}  // namespace snake

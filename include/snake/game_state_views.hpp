#ifndef SNAKE_GAME_STATE_VIEWS_HPP
#define SNAKE_GAME_STATE_VIEWS_HPP

#include "snake/game_messages.hpp"
#include "snake/generic_view.hpp"

namespace snake {

// ============================================================================
// View Decorators - Read-only field extractors
// ============================================================================
// View decorators extract fields from state for read-only access without
// mutation. They follow the `view_*` naming pattern (vs `over_*` for lenses).
// - Return a function that takes state and additional args
// - Pass extracted fields to operation
// - Return operation result directly (not wrapped in state)
//
// Usage pattern:
//   auto extractor = view_board_and_snakes(generateFood);  // Create extractor
//   Point pos = extractor(state, random_int_fn);               // Apply to state

/**
 * @brief View decorator: Extract board and snakes for read-only access
 *
 * Returns a decorator that extracts board and snakes from the arena state and passes
 * them to the operation along with any additional arguments. Does not mutate state.
 *
 * Example usage:
 *   auto extractor = view_board_and_snakes(generateRandomFoodPosition);
 *   Point pos = extractor(state, random_int_fn);
 *
 * @tparam TOpFn Function type: (Board, snakes, args...) -> Result
 * @param op_fn Operation to apply
 * @return View transformer: (classic_arena_authority::State, args...) -> Result
 */
template <typename TOpFn>
auto view_board_and_snakes(TOpFn op_fn) {
  return view(read<&classic_arena_authority::State::board, &classic_arena_authority::State::snakes>, std::move(op_fn));
}

}  // namespace snake

#endif  // SNAKE_GAME_STATE_VIEWS_HPP

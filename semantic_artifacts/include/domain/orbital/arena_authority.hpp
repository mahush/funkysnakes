#pragma once

#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

#include "domain/common/game_types.hpp"
#include "domain/common/random_source.hpp"
#include "domain/common/start_layout.hpp"
#include "domain/orbital/arena_events.hpp"
#include "domain/orbital/food_identity_authority.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"

namespace snake {
namespace orbital {
namespace arena_authority {

/**
 * Orbital Arena Authority - owns the actual world of an Orbital Orders round
 *
 * Owns the board, the snakes, the food and the executing order of each snake with its route.
 * It decides whether a transmitted order actually activates, and owns the complete sequence of one
 * step: activation, movement along routes (or straight on), collisions with dropped segments,
 * food collection, order completion and food replenishment. Growth and collision rules are classic's. The nested
 * snake_authority owns the body and life of one snake. The nested food_identity_authority owns which food is known by
 * which id: the Arena Authority gives it the food at round start and, after every step it runs, the step, the
 * positions eaten in it and the food after it.
 *
 * Out of scope: selected orders (Order Selection Authority), the transmission opportunities and the step a transmitted
 * order first takes part in (Transmission Schedule Policy), points, round duration and conclusion (Round Authority).
 * The Arena Authority reports events; it does not value them.
 *
 * Within the events of one step:
 * - interruption of an executing order precedes collection under the newer one;
 * - collisions precede collection; an order whose snake died ends ELIMINATED right after them,
 *   so a lethal arrival at the target does not complete the order;
 * - collection precedes completion of the order that collected;
 * - an order completed at activation (head already at target) precedes collection without order.
 *
 * @esa role Domain Authority
 */

/**
 * @brief The order a snake currently executes
 */
struct ExecutingOrder {
  OrderNumber id;
  Point target;
  std::vector<Direction> remaining_route;  // Moves still to take, one per step
};

/**
 * @brief Configuration of the world at round start
 */
struct RoundSetup {
  RoundId round;
  StartLayout layout;
  FoodPositions start_food;  // Food placed at start; topped up to the Food Policy's minimum
};

struct View;

/**
 * @brief Arena state owned by the Orbital Arena Authority
 *
 * A value that callers store, pass and replace with the results of the transitions below. Its
 * fields are private: the world is read through the queries and evolves only through the
 * transitions.
 */
class State {
 private:
  State(RoundId round, Board board) : round_{round}, board_{board} {}

  RoundId round_;
  Board board_;
  PerPlayerSnakes snakes_;
  FoodPositions food_;
  food_identity_authority::State food_ids_;       // Which food is known by which id
  std::map<PlayerId, ExecutingOrder> executing_;  // Per snake
  StepId last_completed_step_{0};                 // Last completed step
  bool execution_ended_{false};                   // Execution of the round has ended

  // Construction
  friend State startRound(const RandomIntGeneratorFn& random_int_fn, const RoundSetup& setup);

  // Transitions
  friend std::tuple<State, std::vector<ActivationOutcome>, ArenaEvents> tick(const RandomIntGeneratorFn& random_int_fn,
                                                                             State state,
                                                                             const std::vector<Order>& orders);
  friend std::tuple<State, ArenaEvents> endRound(State state);

  // Queries
  friend bool anySnakeAlive(const State& state);
  friend std::set<PlayerId> alivePlayers(const State& state);
  friend StepId lastCompletedStep(const State& state);
  friend StepId upcomingStep(const State& state);
  friend std::optional<StepId> expectedCompletionStep(const State& state, const PlayerId& player);
  friend std::optional<std::vector<Direction>> routeIfActivatedNow(const State& state,
                                                                   const PlayerId& player,
                                                                   Point target);
  friend std::map<FoodId, Point> identifiedFood(const State& state);
  friend View view(const State& state);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

/**
 * @brief Start the world of a round
 *
 * @param random_int_fn Random number source for food placement
 * @param setup Configuration of the world
 * @return World without executing orders, food topped up to the Food Policy's minimum and identified in placement
 *         order
 * @throws std::invalid_argument if a snake does not lie wholly on the board, snakes overlap, or the start food lies off
 *         the board or lists a cell twice
 */
State startRound(const RandomIntGeneratorFn& random_int_fn, const RoundSetup& setup);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * @brief Advance the world by one step
 *
 * The step's orders (at most one per player) are evaluated first; a valid one interrupts whatever its
 * snake executes. Each is evaluated against its own player's snake only, so the order in which
 * different players' orders are supplied changes neither the world nor any player's outcome. Then
 * all snakes move and the step's consequences are established.
 *
 * After the step, the food is identified anew: the ids of the food eaten in it are freed, and food without an id
 * takes one, drops before replenishment.
 *
 * Orders of another round, and every order once execution has ended, are rejected with
 * ROUND_ENDED; after the end, a step changes nothing else.
 *
 * Parameter order: bound parameters first (for bindFront), then state.
 *
 * @param random_int_fn Random number source for food placement
 * @param state Current world
 * @param orders Orders to try to activate, at most one per player
 * @return Tuple of (world after the step, activation outcomes as the orders were supplied, events of the step in
 *         order)
 */
std::tuple<State, std::vector<ActivationOutcome>, ArenaEvents> tick(const RandomIntGeneratorFn& random_int_fn,
                                                                    State state,
                                                                    const std::vector<Order>& orders);

/**
 * @brief End execution of the round
 *
 * Executing orders end with ROUND_ENDED; the world stays as it is. No movement, no collection.
 *
 * @param state Current world
 * @return Tuple of (ended world, OrderEnded events for orders that were still executing)
 */
std::tuple<State, ArenaEvents> endRound(State state);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

/**
 * @brief Whether at least one snake is still alive
 *
 * @param state Current world
 * @return True if a snake is alive
 */
bool anySnakeAlive(const State& state);

/**
 * @brief Players whose snake is still alive
 *
 * @param state Current world
 * @return Players with a living snake
 */
std::set<PlayerId> alivePlayers(const State& state);

/**
 * @brief The last step the world completed
 *
 * @param state Current world
 * @return Identity of the last completed step (0 before the first step)
 */
StepId lastCompletedStep(const State& state);

/**
 * @brief The step the world completes with its next tick
 *
 * @param state Current world
 * @return Identity of the step that follows the last completed one
 */
StepId upcomingStep(const State& state);

/**
 * @brief Step at which the player's executing order is expected to complete
 *
 * The snake takes one move of the remaining route per step, so the order completes that many steps
 * after the last completed one unless it is interrupted, the snake dies or execution ends first.
 *
 * @param state Current world
 * @param player The player
 * @return The step of the last remaining move; nothing if no order of the player executes with moves left
 */
std::optional<StepId> expectedCompletionStep(const State& state, const PlayerId& player);

/**
 * @brief Route an order of the player to the target would get if it activated now
 *
 * Activation happens at the start of a step, before movement, so this is the route the next step
 * would plan from the snake's current head and heading.
 *
 * @param state Current world
 * @param player Player whose snake would execute the order
 * @param target Order target
 * @return Moves of the route; empty if the head is at the target; nothing if the player has no
 *         living snake, the target is off the board or execution has ended
 */
std::optional<std::vector<Direction>> routeIfActivatedNow(const State& state, const PlayerId& player, Point target);

/**
 * @brief Food known by an id
 *
 * @param state Current world
 * @return Position of the food holding each given id
 */
std::map<FoodId, Point> identifiedFood(const State& state);

/**
 * @brief A food on the board, with its id if it holds one
 */
struct Food {
  Point position{};
  std::optional<FoodId> id;

  bool operator==(const Food& other) const noexcept { return position == other.position && id == other.id; }
};

using Foods = std::vector<Food>;

/**
 * @brief Projection of the world for presentation
 */
struct View {
  Board board;
  PerPlayerSnakes snakes;
  Foods food;  // In placement order
  std::map<PlayerId, ExecutingOrder> executing;
  StepId step;
  bool ended;
};

/**
 * @brief Project the world
 *
 * @param state Current world
 * @return Snakes, food with its ids, executing orders with their remaining routes, step and whether execution ended
 */
View view(const State& state);

}  // namespace arena_authority
}  // namespace orbital
}  // namespace snake

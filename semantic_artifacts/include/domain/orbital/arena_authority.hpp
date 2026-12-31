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
 * Orbital Arena Authority - owns the world of a round: the board, the snakes, the food and the order each snake
 * executes, and whether a transmitted order activates
 *
 * It does not decide what a player has selected (Order Selection Authority), in which step a transmitted order takes
 * part (Transmission Schedule Policy), an order's route (Routing Policy), points or when the round concludes (Round
 * Authority).
 *
 * @esa role Domain Authority
 */

struct ExecutingOrder {
  OrderNumber id;
  Point target;
  std::vector<Direction> remaining_route;
};

struct RoundSetup {
  RoundId round;
  StartLayout layout;
  FoodPositions start_food;
};

struct View;

class State {
 private:
  State(RoundId round, Board board) : round_{round}, board_{board} {}

  RoundId round_;
  Board board_;
  PerPlayerSnakes snakes_;
  FoodPositions food_;
  food_identity_authority::State food_ids_;
  std::map<PlayerId, ExecutingOrder> executing_;
  StepId last_completed_step_{0};
  bool execution_ended_{false};

  friend State startRound(const RandomIntGeneratorFn& random_int_fn, const RoundSetup& setup);

  friend std::tuple<State, std::vector<ActivationOutcome>, ArenaEvents> tick(const RandomIntGeneratorFn& random_int_fn,
                                                                             State state,
                                                                             const std::vector<Order>& orders);
  friend std::tuple<State, ArenaEvents> endRound(State state);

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

State startRound(const RandomIntGeneratorFn& random_int_fn, const RoundSetup& setup);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * Admitted input: at most one order per player. The order in which they are supplied changes neither the world nor any
 * player's outcome.
 */
std::tuple<State, std::vector<ActivationOutcome>, ArenaEvents> tick(const RandomIntGeneratorFn& random_int_fn,
                                                                    State state,
                                                                    const std::vector<Order>& orders);

std::tuple<State, ArenaEvents> endRound(State state);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

bool anySnakeAlive(const State& state);

std::set<PlayerId> alivePlayers(const State& state);

StepId lastCompletedStep(const State& state);

StepId upcomingStep(const State& state);

std::optional<StepId> expectedCompletionStep(const State& state, const PlayerId& player);

std::optional<std::vector<Direction>> routeIfActivatedNow(const State& state, const PlayerId& player, Point target);

std::map<FoodId, Point> identifiedFood(const State& state);

struct Food {
  Point position{};
  std::optional<FoodId> id;

  bool operator==(const Food& other) const noexcept { return position == other.position && id == other.id; }
};

using Foods = std::vector<Food>;

struct View {
  Board board;
  PerPlayerSnakes snakes;
  Foods food;
  std::map<PlayerId, ExecutingOrder> executing;
  StepId step;
  bool ended;
};

View view(const State& state);

}  // namespace arena_authority
}  // namespace orbital
}  // namespace snake

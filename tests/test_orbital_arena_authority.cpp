// Tests for the Orbital Arena Authority: activation, movement along routes, collection and completion.

#include <gtest/gtest.h>

#include <algorithm>
#include <deque>
#include <map>
#include <memory>
#include <stdexcept>
#include <vector>

#include "domain/orbital/arena_authority.hpp"
#include "domain/orbital/board_setup_policy.hpp"
#include "domain/orbital/food_policy.hpp"
#include "test_printers.hpp"

namespace snake {
namespace orbital {

namespace {

using arena_authority::RoundSetup;
using arena_authority::State;

constexpr RoundId ROUND{1};
const Board BOARD{20, 10};

/**
 * @brief Segments of the snakes, head included, that lie outside the board
 */
std::vector<Point> offBoardSegments(const PerPlayerSnakes& snakes, const Board& board) {
  std::vector<Point> off_board;
  for (const auto& [player, snake] : snakes) {
    std::vector<Point> segments = snake_authority::tail(snake);
    segments.push_back(snake_authority::head(snake));
    for (const Point& segment : segments) {
      if (segment.x < 0 || segment.x >= board.width || segment.y < 0 || segment.y >= board.height) {
        off_board.push_back(segment);
      }
    }
  }
  return off_board;
}

/**
 * @brief Deterministic random source replaying a fixed sequence of values
 */
RandomIntGeneratorFn makeScriptedRandom(std::vector<int> values) {
  auto queue = std::make_shared<std::deque<int>>(values.begin(), values.end());
  return [queue](int /* min */, int /* max */) {
    int value = queue->front();
    queue->pop_front();
    return value;
  };
}

/**
 * @brief Random source that fails the test when consulted
 */
RandomIntGeneratorFn makeNoRandom() {
  return [](int /* min */, int /* max */) -> int {
    ADD_FAILURE() << "unexpected random draw";
    return 0;
  };
}

/**
 * @brief Arena of round ROUND on BOARD with Player A's snake and the given food
 *
 * Filler food is added in row 9 (x >= 15) up to MIN_FOOD_COUNT so that replenishment does not
 * draw random positions unless food is collected.
 */
State makeArena(SnakeSetup snake_a, FoodPositions food) {
  for (int i = static_cast<int>(food.size()); i < food_policy::MIN_FOOD_COUNT; ++i) {
    food.push_back(Point{15 + i, 9});
  }
  return arena_authority::startRound(makeNoRandom(),
                                     RoundSetup{ROUND, StartLayout{BOARD, {{PLAYER_A, snake_a}}}, food});
}

/**
 * @brief Arena with the snakes of Player A and Player B, filled up with food as above
 */
State makeArena(SnakeSetup snake_a, SnakeSetup snake_b, FoodPositions food) {
  for (int i = static_cast<int>(food.size()); i < food_policy::MIN_FOOD_COUNT; ++i) {
    food.push_back(Point{15 + i, 9});
  }
  return arena_authority::startRound(
      makeNoRandom(), RoundSetup{ROUND, StartLayout{BOARD, {{PLAYER_A, snake_a}, {PLAYER_B, snake_b}}}, food});
}

Order orderOfA(int id, Point target) { return Order{ROUND, OrderNumber{id}, PLAYER_A, target}; }

Point headOfA(const State& state) { return snake_authority::head(arena_authority::view(state).snakes.at(PLAYER_A)); }

}  // namespace

/// @section arena_authority::startRound

TEST(OrbitalArenaAuthority, TopsUpFoodToMinimumAtRoundStart) {
  // When: a round starts with one food item
  State state = arena_authority::startRound(
      makeScriptedRandom({1, 1, 2, 1, 3, 1, 4, 1}),
      RoundSetup{ROUND, StartLayout{BOARD, {{PLAYER_A, SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}}}}, {Point{0, 0}}});

  // Then: the board holds the minimum amount of food
  EXPECT_EQ(arena_authority::view(state).food.size(), static_cast<size_t>(food_policy::MIN_FOOD_COUNT));
}

/// @brief A snake's tail used to start one cell left of the board until its first move
TEST(OrbitalArenaAuthority, StartsSnakesWhollyOnBoard) {
  // When: a round starts with the Orbital start layout
  State state = arena_authority::startRound(makeScriptedRandom({20, 1, 21, 1, 22, 1, 23, 1, 24, 1}),
                                            RoundSetup{ROUND, board_setup_policy::startLayout(), {}});

  // Then: every segment of every snake lies on the board
  arena_authority::View view = arena_authority::view(state);
  EXPECT_TRUE(offBoardSegments(view.snakes, view.board).empty());
}

namespace {

class OrbitalArenaAuthorityOffBoardSetup : public ::testing::TestWithParam<SnakeSetup> {};

}  // namespace

/// @brief An invalid start layout is a programming error in the setup, so construction refuses it
TEST_P(OrbitalArenaAuthorityOffBoardSetup, RejectsSetupWithSnakeOffBoard) {
  // When/Then: a setup whose snake's tail ends one cell past an edge of the board is rejected
  EXPECT_THROW(
      arena_authority::startRound(makeNoRandom(), RoundSetup{ROUND, StartLayout{BOARD, {{PLAYER_A, GetParam()}}}, {}}),
      std::invalid_argument);
}

/// The tail ends one cell past the left, right, top and bottom edge: x = -1, x = width, y = -1, y = height
INSTANTIATE_TEST_SUITE_P(Edges,
                         OrbitalArenaAuthorityOffBoardSetup,
                         ::testing::Values(SnakeSetup{Point{2, 5}, Direction::RIGHT, 4},
                                           SnakeSetup{Point{17, 5}, Direction::LEFT, 4},
                                           SnakeSetup{Point{5, 2}, Direction::DOWN, 4},
                                           SnakeSetup{Point{5, 7}, Direction::UP, 4}));

/// @brief An invalid start layout is a programming error in the setup, so construction refuses it
TEST(OrbitalArenaAuthority, RejectsSetupWithOverlappingSnakes) {
  // When/Then: a round whose snakes share a cell is rejected
  EXPECT_THROW(
      arena_authority::startRound(makeNoRandom(),
                                  RoundSetup{ROUND,
                                             StartLayout{BOARD,
                                                         {{PLAYER_A, SnakeSetup{Point{10, 5}, Direction::RIGHT, 3}},
                                                          {PLAYER_B, SnakeSetup{Point{9, 5}, Direction::UP, 2}}}},
                                             {}}),
      std::invalid_argument);
}

/// @brief A cell holds at most one food, so construction refuses start food listing a cell twice
TEST(OrbitalArenaAuthority, RejectsSetupWithDuplicateStartFood) {
  // When/Then: a round whose start food lists (3,3) twice is rejected
  EXPECT_THROW(arena_authority::startRound(
                   makeNoRandom(),
                   RoundSetup{ROUND,
                              StartLayout{BOARD, {{PLAYER_A, SnakeSetup{Point{10, 5}, Direction::RIGHT, 3}}}},
                              {Point{3, 3}, Point{1, 1}, Point{3, 3}}}),
               std::invalid_argument);
}

/// @brief Food no snake can reach would still take an id, so construction refuses start food off the board
TEST(OrbitalArenaAuthority, RejectsSetupWithStartFoodOffBoard) {
  // When/Then: a round whose start food lies at (20,3), one column right of the board, is rejected
  EXPECT_THROW(arena_authority::startRound(
                   makeNoRandom(),
                   RoundSetup{ROUND,
                              StartLayout{BOARD, {{PLAYER_A, SnakeSetup{Point{10, 5}, Direction::RIGHT, 3}}}},
                              {Point{3, 3}, Point{20, 3}}}),
               std::invalid_argument);
}

/// @section arena_authority::tick

/// @subsection movement

TEST(OrbitalArenaAuthority, MovesStraightOnWithoutExecutingOrder) {
  // Given: a snake heading right without an order
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {});

  // When: a step passes
  auto [next, outcomes, events] = arena_authority::tick(makeNoRandom(), state, {});

  // Then: the snake moved one cell right
  EXPECT_EQ(headOfA(next), (Point{6, 5}));
  EXPECT_TRUE(outcomes.empty());
  EXPECT_TRUE(events.empty());
}

/// @brief Activation happens before movement, so the snake already turns on the activation step
TEST(OrbitalArenaAuthority, MovesAlongRouteFromActivationStep) {
  // Given: a snake heading right at (5,5)
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {});

  // When: an order to (5,2) activates
  auto [next, outcomes, events] = arena_authority::tick(makeNoRandom(), state, {orderOfA(1, Point{5, 2})});

  // Then: the route turns up at once and the snake moved up
  ASSERT_EQ(outcomes.size(), 1U);
  EXPECT_EQ(std::get<OrderActivated>(outcomes[0]),
            (OrderActivated{OrderNumber{1}, PLAYER_A, std::nullopt, {Direction::UP, Direction::UP, Direction::UP}}));
  EXPECT_EQ(headOfA(next), (Point{5, 4}));
}

/// @subsection completion

TEST(OrbitalArenaAuthority, CompletesOrderWhenHeadReachesTarget) {
  // Given: an executing order to (7,5), two cells ahead
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {orderOfA(1, Point{7, 5})});

  // When: the next step passes
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {});

  // Then: the order completed on arrival and no order executes any more
  EXPECT_EQ(headOfA(next), (Point{7, 5}));
  EXPECT_EQ(next_events, (ArenaEvents{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::COMPLETED, std::nullopt}}));
  EXPECT_TRUE(arena_authority::view(next).executing.empty());
}

TEST(OrbitalArenaAuthority, MovesStraightOnAfterCompletion) {
  // Given: an order to (6,5) completed on the activation step
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {orderOfA(1, Point{6, 5})});

  // When: the next step passes
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {});

  // Then: the snake continued straight on
  EXPECT_EQ(headOfA(next), (Point{7, 5}));
  EXPECT_TRUE(next_events.empty());
}

/// @brief A head already at the target completes before movement; the snake then moves straight on
TEST(OrbitalArenaAuthority, CompletesOrderAtActivationWhenHeadIsAtTarget) {
  // Given: a snake with its head at (5,5)
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {});

  // When: an order to (5,5) activates
  auto [next, outcomes, events] = arena_authority::tick(makeNoRandom(), state, {orderOfA(1, Point{5, 5})});

  // Then: it activated with an empty route, completed, and the snake moved on
  EXPECT_EQ(outcomes, (std::vector<ActivationOutcome>{OrderActivated{OrderNumber{1}, PLAYER_A, std::nullopt, {}}}));
  EXPECT_EQ(events, (ArenaEvents{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::COMPLETED, std::nullopt}}));
  EXPECT_EQ(headOfA(next), (Point{6, 5}));
}

/// @brief Food collected after an immediate completion belongs to no order
TEST(OrbitalArenaAuthority, ReportsCompletionAtActivationBeforeCollectionWithoutOrder) {
  // Given: a snake at (5,5) with food at (6,5)
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {Point{6, 5}});

  // When: an order to (5,5) activates
  auto [next, outcomes, events] = arena_authority::tick(makeScriptedRandom({0, 0}), state, {orderOfA(1, Point{5, 5})});

  // Then: completion comes first, then collection without an executing order
  EXPECT_EQ(events,
            (ArenaEvents{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::COMPLETED, std::nullopt},
                         FoodCollected{PLAYER_A, Point{6, 5}, std::nullopt}}));
}

/// @subsection collection

TEST(OrbitalArenaAuthority, AttributesCollectionToExecutingOrder) {
  // Given: an executing order to (9,5) with food on the way at (7,5)
  auto [state, outcomes, events] =
      arena_authority::tick(makeNoRandom(),
                            makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {Point{7, 5}}),
                            {orderOfA(1, Point{9, 5})});

  // When: the next step passes
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeScriptedRandom({0, 0}), state, {});

  // Then: the food was collected during the order, and the snake grew
  EXPECT_EQ(next_events, (ArenaEvents{FoodCollected{PLAYER_A, Point{7, 5}, OrderNumber{1}}}));
  EXPECT_EQ(snake_authority::length(arena_authority::view(next).snakes.at(PLAYER_A)), 4U);
}

TEST(OrbitalArenaAuthority, ReportsCollectionWithoutOrderWhenNoneExecutes) {
  // Given: a snake without an order and food ahead
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {Point{6, 5}});

  // When: a step passes
  auto [next, outcomes, events] = arena_authority::tick(makeScriptedRandom({0, 0}), state, {});

  // Then: the collection belongs to no order
  EXPECT_EQ(events, (ArenaEvents{FoodCollected{PLAYER_A, Point{6, 5}, std::nullopt}}));
}

/// @brief Collecting food at the target belongs to the order, and comes before its completion
TEST(OrbitalArenaAuthority, ReportsCollectionAtTargetBeforeCompletion) {
  // Given: a snake at (5,5) with food at (6,5)
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {Point{6, 5}});

  // When: an order to (6,5) activates
  auto [next, outcomes, events] = arena_authority::tick(makeScriptedRandom({0, 0}), state, {orderOfA(1, Point{6, 5})});

  // Then: the food is collected during the order, then the order completes
  EXPECT_EQ(events,
            (ArenaEvents{FoodCollected{PLAYER_A, Point{6, 5}, OrderNumber{1}},
                         OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::COMPLETED, std::nullopt}}));
}

/// @brief Food vanishing at the target does not invalidate a positional order
TEST(OrbitalArenaAuthority, CompletesOrderAtTargetWithoutFood) {
  // Given: an executing order to (7,5) where no food lies
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {orderOfA(1, Point{7, 5})});

  // When: the snake arrives
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {});

  // Then: the order completes
  EXPECT_EQ(next_events, (ArenaEvents{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::COMPLETED, std::nullopt}}));
}

/// @subsection interruption

/// @brief A newer order does not wait for the executing order's destination
TEST(OrbitalArenaAuthority, InterruptsExecutingOrderWithNewerOne) {
  // Given: F to (12,5) executes
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {orderOfA(1, Point{12, 5})});

  // When: G to (6,2) activates
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {orderOfA(2, Point{6, 2})});

  // Then: G interrupts F, F ends interrupted by G, and the snake follows G
  ASSERT_EQ(next_outcomes.size(), 1U);
  EXPECT_EQ(std::get<OrderActivated>(next_outcomes[0]).interrupted, OrderNumber{1});
  EXPECT_EQ(next_events, (ArenaEvents{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::INTERRUPTED, OrderNumber{2}}}));
  EXPECT_EQ(headOfA(next), (Point{6, 4}));
  EXPECT_EQ(arena_authority::view(next).executing.at(PLAYER_A).id, OrderNumber{2});
}

/// @brief The newer order activates before movement, so food on that step belongs to it
TEST(OrbitalArenaAuthority, ReportsInterruptionBeforeCollectionUnderNewerOrder) {
  // Given: F to (12,5) executes and food lies at (7,5)
  auto [state, outcomes, events] =
      arena_authority::tick(makeNoRandom(),
                            makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {Point{7, 5}}),
                            {orderOfA(1, Point{12, 5})});

  // When: G to (9,5) activates on the step that reaches the food
  auto [next, next_outcomes, next_events] =
      arena_authority::tick(makeScriptedRandom({0, 0}), state, {orderOfA(2, Point{9, 5})});

  // Then: F is interrupted first, then the food is collected under G
  EXPECT_EQ(next_events,
            (ArenaEvents{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::INTERRUPTED, OrderNumber{2}},
                         FoodCollected{PLAYER_A, Point{7, 5}, OrderNumber{2}}}));
}

/// @brief A newer order activated on the arrival step interrupts the old order before it can arrive
TEST(OrbitalArenaAuthority, InterruptsOrderThatWouldArriveOnActivationStep) {
  // Given: F to (7,5) executes and would arrive on the next step
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {orderOfA(1, Point{7, 5})});

  // When: G to (7,2) activates on that step
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {orderOfA(2, Point{7, 2})});

  // Then: F is interrupted, not completed
  EXPECT_EQ(next_events, (ArenaEvents{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::INTERRUPTED, OrderNumber{2}}}));
}

/// @subsection rejection

TEST(OrbitalArenaAuthority, RejectsOrderWithTargetOffBoard) {
  // Given: a snake without an order
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {});

  // When: an order to a position outside the board is evaluated
  auto [next, outcomes, events] = arena_authority::tick(makeNoRandom(), state, {orderOfA(1, Point{20, 5})});

  // Then: it is rejected and the snake moves straight on
  EXPECT_EQ(
      outcomes,
      (std::vector<ActivationOutcome>{OrderRejected{OrderNumber{1}, PLAYER_A, RejectionReason::TARGET_OFF_BOARD}}));
  EXPECT_EQ(headOfA(next), (Point{6, 5}));
}

/// @brief A rejected newer order leaves the executing order and its route in place
TEST(OrbitalArenaAuthority, KeepsExecutingOrderWhenNewerOneIsRejected) {
  // Given: F to (12,5) executes
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {orderOfA(1, Point{12, 5})});

  // When: an invalid newer order is evaluated
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {orderOfA(2, Point{-1, 0})});

  // Then: F still executes and the snake follows it
  EXPECT_TRUE(next_events.empty());
  EXPECT_EQ(arena_authority::view(next).executing.at(PLAYER_A).id, OrderNumber{1});
  EXPECT_EQ(headOfA(next), (Point{7, 5}));
}

/// @brief In a distributed realization an order of an earlier round may still arrive
TEST(OrbitalArenaAuthority, RejectsOrderOfAnotherRound) {
  // Given: a snake in round ROUND
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {});

  // When: an order of another round is evaluated
  auto [next, outcomes, events] =
      arena_authority::tick(makeNoRandom(), state, {Order{RoundId{2}, OrderNumber{1}, PLAYER_A, Point{5, 2}}});

  // Then: it is rejected because its round has ended
  EXPECT_EQ(outcomes,
            (std::vector<ActivationOutcome>{OrderRejected{OrderNumber{1}, PLAYER_A, RejectionReason::ROUND_ENDED}}));
}

/// @subsection collisions

/// @brief Classic rule: only the victim of a bite is cut, and its cut segments become food
TEST(OrbitalArenaAuthority, CutsBittenSnakeAndDropsItsTailAsFood) {
  // Given: A at (4,4) heads up; B at (6,3) heads right with tail (5,3),(4,3),(3,3)
  State state = makeArena(SnakeSetup{Point{4, 4}, Direction::UP, 2}, SnakeSetup{Point{6, 3}, Direction::RIGHT, 4}, {});

  // When: a step passes
  auto [next, outcomes, events] = arena_authority::tick(makeNoRandom(), state, {});

  // Then: A bit B at (4,3), B lost its tail from there, and A collected the dropped segment
  EXPECT_EQ(events, (ArenaEvents{Bitten{PLAYER_B, PLAYER_A}, FoodCollected{PLAYER_A, Point{4, 3}, std::nullopt}}));
  EXPECT_EQ(snake_authority::length(arena_authority::view(next).snakes.at(PLAYER_B)), 3U);
}

/// @brief A nonlethal bite leaves the biter's executing order in place
TEST(OrbitalArenaAuthority, KeepsOrderOfSnakeInvolvedInNonlethalBite) {
  // Given: B executes an order to (12,3) and A will bite B's tail on the next step
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(),
      makeArena(SnakeSetup{Point{4, 5}, Direction::UP, 2}, SnakeSetup{Point{5, 3}, Direction::RIGHT, 4}, {}),
      {Order{ROUND, OrderNumber{1}, PLAYER_B, Point{12, 3}}});

  // When: the bite happens
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {});

  // Then: B's order still executes
  EXPECT_EQ(next_events.front(), (ArenaEvent{Bitten{PLAYER_B, PLAYER_A}}));
  EXPECT_EQ(arena_authority::view(next).executing.at(PLAYER_B).id, OrderNumber{1});
}

TEST(OrbitalArenaAuthority, EndsOrderOfSnakeThatDied) {
  // Given: A executes an order to (12,5); A's and B's heads are next to each other, moving towards each other
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(),
      makeArena(SnakeSetup{Point{4, 5}, Direction::RIGHT, 2}, SnakeSetup{Point{7, 5}, Direction::LEFT, 2}, {}),
      {orderOfA(1, Point{12, 5})});

  // When: the heads meet
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {});

  // Then: both died, and A's order ended with its elimination right after the collision
  ASSERT_GE(next_events.size(), 2U);
  EXPECT_EQ(next_events[0], (ArenaEvent{MutualBite{PLAYER_A, PLAYER_B}}));
  EXPECT_EQ(next_events[1], (ArenaEvent{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::ELIMINATED, std::nullopt}}));
  EXPECT_TRUE(arena_authority::view(next).executing.empty());
}

/// @brief Reaching the target in a lethal collision fails the order instead of completing it
TEST(OrbitalArenaAuthority, FailsOrderOnLethalArrival) {
  // Given: A at (5,5) heading right, B at (6,4) heading down; both heads will enter (6,5)
  State state =
      makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 2}, SnakeSetup{Point{6, 4}, Direction::DOWN, 2}, {});

  // When: an order of A to (6,5) activates on that step
  auto [next, outcomes, events] = arena_authority::tick(makeNoRandom(), state, {orderOfA(1, Point{6, 5})});

  // Then: both died head-on and A's order is eliminated, not completed
  EXPECT_EQ(headOfA(next), (Point{6, 5}));
  EXPECT_EQ(events.front(), (ArenaEvent{MutualBite{PLAYER_A, PLAYER_B}}));
  EXPECT_EQ(events.at(1), (ArenaEvent{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::ELIMINATED, std::nullopt}}));
  EXPECT_EQ(std::count(events.begin(),
                       events.end(),
                       ArenaEvent{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::COMPLETED, std::nullopt}}),
            0);
}

TEST(OrbitalArenaAuthority, RejectsOrderForDeadSnake) {
  // Given: A and B died in a head-on collision
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(),
      makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 2}, SnakeSetup{Point{7, 5}, Direction::LEFT, 2}, {}),
      {});

  // When: an order for A is evaluated
  auto [next, next_outcomes, next_events] = arena_authority::tick(makeNoRandom(), state, {orderOfA(1, Point{2, 2})});

  // Then: it is rejected
  EXPECT_EQ(next_outcomes,
            (std::vector<ActivationOutcome>{OrderRejected{OrderNumber{1}, PLAYER_A, RejectionReason::SNAKE_DEAD}}));
}

/// @section arena_authority::identifiedFood

TEST(OrbitalArenaAuthority, IdentifiesStartFoodInPlacementOrder) {
  // Given: a round started with food at (6,5), filled up in row 9
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {Point{6, 5}});

  // When: the Arena Authority is asked which food is known by which id
  std::map<FoodId, Point> identified = arena_authority::identifiedFood(state);

  // Then: (6,5) holds 0 and the filler food the following ids
  EXPECT_EQ(identified,
            (std::map<FoodId, Point>{{FoodId{0}, Point{6, 5}},
                                     {FoodId{1}, Point{16, 9}},
                                     {FoodId{2}, Point{17, 9}},
                                     {FoodId{3}, Point{18, 9}},
                                     {FoodId{4}, Point{19, 9}}}));
}

TEST(OrbitalArenaAuthority, FreesIdOfCollectedFoodAndIdentifiesReplenishedFood) {
  // Given: a snake at (5,5) heading right towards food at (6,5), which holds 0
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {Point{6, 5}});

  // When: a step passes in which the snake collects it and food is replenished at (0,0)
  auto [next, outcomes, events] = arena_authority::tick(makeScriptedRandom({0, 0}), state, {});

  // Then: 0 is held by no food, and the replenished food holds 5
  EXPECT_EQ(arena_authority::identifiedFood(next),
            (std::map<FoodId, Point>{{FoodId{1}, Point{16, 9}},
                                     {FoodId{2}, Point{17, 9}},
                                     {FoodId{3}, Point{18, 9}},
                                     {FoodId{4}, Point{19, 9}},
                                     {FoodId{5}, Point{0, 0}}}));
}

/// @section arena_authority::view

TEST(OrbitalArenaAuthority, ShowsFoodWithItsIdsInPlacementOrder) {
  // Given: a round started with food in row 0, one item more than there are ids
  FoodPositions row;
  for (int x = 0; x <= food_policy::FOOD_ID_COUNT; ++x) {
    row.push_back(Point{x, 0});
  }
  State state = makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, row);

  // When: the world is projected
  arena_authority::Foods food = arena_authority::view(state).food;

  // Then: the view shows the food in order, the first holding 0 and the last none
  EXPECT_EQ(food.front(), (arena_authority::Food{Point{0, 0}, FoodId{0}}));
  EXPECT_EQ(food.back(), (arena_authority::Food{Point{food_policy::FOOD_ID_COUNT, 0}, std::nullopt}));
}

/// @section arena_authority::anySnakeAlive

TEST(OrbitalArenaAuthority, ReportsNoSnakeAliveAfterBothDied) {
  // Given: A and B died in a head-on collision
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(),
      makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 2}, SnakeSetup{Point{7, 5}, Direction::LEFT, 2}, {}),
      {});

  // When: the Arena Authority is asked whether a snake is alive
  bool alive = arena_authority::anySnakeAlive(state);

  // Then: none is
  EXPECT_FALSE(alive);
}

/// @section arena_authority::routeIfActivatedNow

/// @brief Lets players preview the route of an order in transit from where the snake is now
TEST(OrbitalArenaAuthority, ReportsRouteActivationWouldPlanNow) {
  // Given: A's snake at (4,2) heading right
  State state = makeArena(SnakeSetup{Point{4, 2}, Direction::RIGHT, 3}, {});

  // When: the route to (8,5) is asked for
  std::optional<std::vector<Direction>> route = arena_authority::routeIfActivatedNow(state, PLAYER_A, Point{8, 5});

  // Then: it follows the heading to column 8, then turns down to row 5
  using D = Direction;
  EXPECT_EQ(route, (std::vector<Direction>{D::RIGHT, D::RIGHT, D::RIGHT, D::RIGHT, D::DOWN, D::DOWN, D::DOWN}));
}

TEST(OrbitalArenaAuthority, ReportsNoRouteToTargetOffBoard) {
  // Given: A's snake on the board
  State state = makeArena(SnakeSetup{Point{4, 2}, Direction::RIGHT, 3}, {});

  // When: the route to a position outside the board is asked for
  std::optional<std::vector<Direction>> route = arena_authority::routeIfActivatedNow(state, PLAYER_A, Point{25, 5});

  // Then: there is none
  EXPECT_FALSE(route.has_value());
}

TEST(OrbitalArenaAuthority, ReportsNoRouteForDeadSnake) {
  // Given: A and B died in a head-on collision
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(),
      makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 2}, SnakeSetup{Point{7, 5}, Direction::LEFT, 2}, {}),
      {});

  // When: A's route to (2,2) is asked for
  std::optional<std::vector<Direction>> route = arena_authority::routeIfActivatedNow(state, PLAYER_A, Point{2, 2});

  // Then: there is none
  EXPECT_FALSE(route.has_value());
}

TEST(OrbitalArenaAuthority, ReportsNoRouteAfterRoundEnded) {
  // Given: the round ended while A's snake was alive
  auto [ended, end_events] = arena_authority::endRound(makeArena(SnakeSetup{Point{4, 2}, Direction::RIGHT, 3}, {}));

  // When: A's route to (8,5) is asked for
  std::optional<std::vector<Direction>> route = arena_authority::routeIfActivatedNow(ended, PLAYER_A, Point{8, 5});

  // Then: there is none
  EXPECT_FALSE(route.has_value());
}

/// @section arena_authority::upcomingStep

TEST(OrbitalArenaAuthority, NamesStepAfterLastCompletedOneAsUpcoming) {
  // Given: the world completed step 1
  auto [state, outcomes, events] =
      arena_authority::tick(makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {});

  // When: the upcoming step is asked for
  StepId upcoming = arena_authority::upcomingStep(state);

  // Then: it is step 2
  EXPECT_EQ(upcoming, StepId{2});
}

/// @section arena_authority::expectedCompletionStep

TEST(OrbitalArenaAuthority, ExpectsCompletionAfterRemainingMoves) {
  // Given: an order to (5,2) activated at step 1 with the snake at (5,5), two moves before the target remain
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {orderOfA(1, Point{5, 2})});

  // When: the expected completion is asked for
  std::optional<StepId> completion = arena_authority::expectedCompletionStep(state, PLAYER_A);

  // Then: it is step 3
  EXPECT_EQ(completion, StepId{3});
}

TEST(OrbitalArenaAuthority, ExpectsNoCompletionWithoutExecutingOrder) {
  // When: the expected completion is asked for a snake without an executing order
  std::optional<StepId> completion =
      arena_authority::expectedCompletionStep(makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), PLAYER_A);

  // Then: there is none
  EXPECT_FALSE(completion.has_value());
}

/// @section arena_authority::endRound

TEST(OrbitalArenaAuthority, EndsExecutingOrdersWhenRoundEnds) {
  // Given: an executing order
  auto [state, outcomes, events] = arena_authority::tick(
      makeNoRandom(), makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}), {orderOfA(1, Point{12, 5})});

  // When: the round ends
  auto [ended, end_events] = arena_authority::endRound(state);

  // Then: the order ended with the round, no order executes and the world is unchanged
  EXPECT_EQ(end_events, (ArenaEvents{OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::ROUND_ENDED, std::nullopt}}));
  EXPECT_TRUE(arena_authority::view(ended).executing.empty());
  EXPECT_TRUE(arena_authority::view(ended).ended);
  EXPECT_EQ(headOfA(ended), headOfA(state));
}

/// @brief In a distributed realization a transmitted order may arrive after the round ended
TEST(OrbitalArenaAuthority, RejectsOrdersAndKeepsWorldAfterRoundEnded) {
  // Given: the round ended
  auto [ended, end_events] = arena_authority::endRound(makeArena(SnakeSetup{Point{5, 5}, Direction::RIGHT, 3}, {}));

  // When: a step with an order is requested
  auto [next, outcomes, events] = arena_authority::tick(makeNoRandom(), ended, {orderOfA(1, Point{5, 2})});

  // Then: the order is rejected and nothing moves
  EXPECT_EQ(outcomes,
            (std::vector<ActivationOutcome>{OrderRejected{OrderNumber{1}, PLAYER_A, RejectionReason::ROUND_ENDED}}));
  EXPECT_TRUE(events.empty());
  EXPECT_EQ(headOfA(next), (Point{5, 5}));
  EXPECT_EQ(arena_authority::lastCompletedStep(next), arena_authority::lastCompletedStep(ended));
}

}  // namespace orbital
}  // namespace snake

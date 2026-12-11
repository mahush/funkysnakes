// Tests for the Routing Policy: head, heading and target -> route of moves.

#include <gtest/gtest.h>

#include <vector>

#include "domain/common/snake_authority_evolve.hpp"
#include "domain/orbital/routing_policy.hpp"
#include "test_printers.hpp"

namespace snake {
namespace orbital {

namespace {

using Route = std::vector<Direction>;

constexpr Direction U = Direction::UP;
constexpr Direction D = Direction::DOWN;
constexpr Direction L = Direction::LEFT;
constexpr Direction R = Direction::RIGHT;

}  // namespace

/// @section routing_policy::planRoute

/// @subsection route shape

TEST(RoutingPolicy, FollowsHeadingUntilAlignedThenTurnsOnce) {
  // When: a route to a target ahead and below is planned
  Route route = routing_policy::planRoute(Point{2, 2}, R, Point{5, 4}, Board{10, 10});

  // Then: the snake keeps its heading for three moves, then turns down for two
  EXPECT_EQ(route, (Route{R, R, R, D, D}));
}

/// @brief An already aligned snake turns at once: the first leg has length zero
TEST(RoutingPolicy, TurnsImmediatelyWhenAlreadyAligned) {
  // When: a route to a target straight above the head is planned
  Route route = routing_policy::planRoute(Point{2, 5}, R, Point{2, 3}, Board{10, 10});

  // Then: the snake turns up immediately
  EXPECT_EQ(route, (Route{U, U}));
}

TEST(RoutingPolicy, GoesStraightToTargetOnTheLineAhead) {
  // When: a route to a target in the row ahead is planned
  Route route = routing_policy::planRoute(Point{2, 2}, R, Point{4, 2}, Board{10, 10});

  // Then: the snake goes straight
  EXPECT_EQ(route, (Route{R, R}));
}

/// @brief The first leg only moves forwards, so a target behind on the same line is reached through the edge
TEST(RoutingPolicy, WrapsAroundToTargetOnTheLineBehind) {
  // When: a route to a target in the row behind is planned
  Route route = routing_policy::planRoute(Point{2, 2}, R, Point{0, 2}, Board{5, 5});

  // Then: the snake goes straight on through the edge
  EXPECT_EQ(route, (Route{R, R, R}));
}

TEST(RoutingPolicy, PlansEmptyRouteWhenHeadIsAtTarget) {
  // When: a route to the head's own position is planned
  Route route = routing_policy::planRoute(Point{3, 3}, U, Point{3, 3}, Board{10, 10});

  // Then: there is nothing to move
  EXPECT_TRUE(route.empty());
}

/// @subsection final leg

/// @brief The turn goes where the player sees the target, even when the way across the edge is shorter
TEST(RoutingPolicy, TurnsTowardsTargetWithoutWrappingOnFinalLeg) {
  // When: a route to a target far below the head, closer across the top edge, is planned
  Route route = routing_policy::planRoute(Point{2, 1}, R, Point{2, 8}, Board{10, 10});

  // Then: the snake turns down and goes seven cells instead of wrapping up through the edge
  EXPECT_EQ(route, (Route{D, D, D, D, D, D, D}));
}

namespace {

struct TurnCase {
  Direction heading;
  Point target;
  Route expected_route;
};

class RoutingPolicyTurn : public ::testing::TestWithParam<TurnCase> {};

}  // namespace

TEST_P(RoutingPolicyTurn, TurnsTowardsTargetSideAsSeenOnScreen) {
  // When: a route from (2,2) to a target off the heading's line is planned
  Route route = routing_policy::planRoute(Point{2, 2}, GetParam().heading, GetParam().target, Board{6, 6});

  // Then: the final leg leads towards the target's side
  EXPECT_EQ(route, GetParam().expected_route);
}

INSTANTIATE_TEST_SUITE_P(Headings,
                         RoutingPolicyTurn,
                         ::testing::Values(TurnCase{R, Point{2, 0}, Route{U, U}},
                                           TurnCase{R, Point{2, 5}, Route{D, D, D}},
                                           TurnCase{D, Point{0, 2}, Route{L, L}},
                                           TurnCase{D, Point{5, 2}, Route{R, R, R}},
                                           TurnCase{L, Point{2, 0}, Route{U, U}},
                                           TurnCase{U, Point{5, 2}, Route{R, R, R}}));

/// @subsection agreement with snake movement

namespace {

struct ReachCase {
  Direction heading;
  Point target;
};

class RoutingPolicyReach : public ::testing::TestWithParam<ReachCase> {};

}  // namespace

/// @brief The Arena Authority executes routes with the Snake Authority, which ignores reversals for longer snakes
TEST_P(RoutingPolicyReach, LeadsLongSnakeToTarget) {
  // Given: a snake of length four heading in some direction
  snake_authority::Snake snake = snake_authority::initial(Point{3, 3}, GetParam().heading, 4);

  // When: the snake follows a planned route move by move
  Route route = routing_policy::planRoute(Point{3, 3}, GetParam().heading, GetParam().target, Board{7, 6});
  for (Direction move : route) {
    snake = snake_authority::move(snake, move, Board{7, 6});
  }

  // Then: its head ends on the target
  EXPECT_EQ(snake_authority::head(snake), GetParam().target);
}

INSTANTIATE_TEST_SUITE_P(TargetsAroundTheHead,
                         RoutingPolicyReach,
                         ::testing::Values(ReachCase{R, Point{1, 1}},
                                           ReachCase{R, Point{5, 5}},
                                           ReachCase{L, Point{0, 3}},
                                           ReachCase{L, Point{6, 0}},
                                           ReachCase{U, Point{3, 5}},
                                           ReachCase{U, Point{0, 4}},
                                           ReachCase{D, Point{6, 2}},
                                           ReachCase{D, Point{3, 0}}));

}  // namespace orbital
}  // namespace snake

#pragma once

#include <vector>

#include "domain/common/game_primitives.hpp"

namespace snake {
namespace orbital {
namespace routing_policy {

/**
 * Routing Policy - decides the route a snake takes towards an order's target
 *
 * It does not decide whether an order activates or when its moves are taken (Arena Authority).
 *
 * @esa role Domain Policy
 */

/**
 * Admitted input: a target on the board.
 */
std::vector<Direction> planRoute(Point head, Direction heading, Point target, const Board& board);

}  // namespace routing_policy
}  // namespace orbital
}  // namespace snake

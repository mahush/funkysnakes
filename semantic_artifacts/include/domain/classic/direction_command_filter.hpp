#pragma once

#include <deque>
#include <map>
#include <optional>

#include "domain/common/game_types.hpp"

namespace snake {

namespace game_boundary {
struct Steer;
}  // namespace game_boundary

// A player's intended turn, as received at the Domain System Boundary
using DirectionCommand = game_boundary::Steer;

namespace direction_command_filter {

/**
 * Steering Authority - owns the evolution of each player's buffered steering intentions: acceptance, cancellation,
 * queue limit and handing out one turn per player at a time
 *
 * @esa role Domain Authority
 */

// Maximum number of pending directions per player
constexpr size_t MAX_QUEUE_SIZE = 2;

// Internal type for per-player direction queues
using PerPlayerDirectionQueue = std::map<PlayerId, std::deque<Direction>>;

/**
 * @brief Module state for direction command filtering
 *
 * Encapsulates the internal state of the direction command filter module.
 * Domain code should treat this as an opaque type.
 */
struct State {
  PerPlayerDirectionQueue queues;
};

/**
 * @brief Check if two directions are opposite (180° turn)
 */
bool is_opposite(Direction a, Direction b);

/**
 * @brief Add incoming direction command with filtering logic
 *
 * Filtering rules:
 * 1. If opposite of first queued direction → clear queue (player changed mind)
 * 2. If 180° turn from effective direction → reject
 * 3. If 0° turn (same as effective) → reject
 * 4. If queue full → reject
 * 5. Otherwise → accept and add to queue
 *
 * @param state Module state containing direction queues
 * @param snakes Snakes per player (for current direction lookup)
 * @param cmd Direction command from player
 * @return Updated state
 */
State try_add(State state, const PerPlayerSnakes& snakes, const DirectionCommand& cmd);

/**
 * @brief Consume next direction from each player's queue (one per player)
 *
 * @param state Module state containing direction queues
 * @return Tuple of (updated state, consumed directions per player)
 */
std::tuple<State, PerPlayerDirection> try_consume_next(State state);

}  // namespace direction_command_filter

}  // namespace snake

#include "domain/classic/steering_authority.hpp"

#include "domain/classic/game_boundary.hpp"

namespace snake {
namespace steering_authority {

bool isOpposite(Direction a, Direction b) {
  return (a == Direction::UP && b == Direction::DOWN) || (a == Direction::DOWN && b == Direction::UP) ||
         (a == Direction::LEFT && b == Direction::RIGHT) || (a == Direction::RIGHT && b == Direction::LEFT);
}

State tryAdd(State state, const PerPlayerSnakes& snakes, const DirectionCommand& cmd) {
  // Look up player's snake
  const auto snake_it = snakes.find(cmd.player);
  if (snake_it == snakes.end()) {
    return state;  // Player not found, no change
  }

  const snake_authority::Snake& snake = snake_it->second;

  // Lazy initialization: create queue if player doesn't have one yet
  auto [queue_it, inserted] = state.queues.try_emplace(cmd.player, std::deque<Direction>{});
  std::deque<Direction>& player_queue = queue_it->second;
  const Direction new_dir = cmd.direction;

  // Rule 1: Undo rule - if opposite of first queued direction, clear queue
  if (!player_queue.empty()) {
    const Direction first_queued = player_queue.front();
    if (isOpposite(new_dir, first_queued)) {
      player_queue.clear();
      // Continue to add the new direction below
    }
  }

  // Determine effective direction (last queued, or snake's current if queue empty)
  const Direction effective_dir = player_queue.empty() ? snake_authority::currentDirection(snake) : player_queue.back();

  // Rule 2: Reject 180° turn from effective direction
  if (isOpposite(new_dir, effective_dir)) {
    return state;  // Reject, return unchanged
  }

  // Rule 3: Reject 0° turn (same as effective)
  if (new_dir == effective_dir) {
    return state;  // Reject, return unchanged
  }

  // Rule 4: Reject if queue is full
  if (player_queue.size() >= MAX_QUEUE_SIZE) {
    return state;  // Reject, return unchanged
  }

  // Rule 5: Accept and add to queue
  player_queue.push_back(new_dir);

  return state;
}

std::tuple<State, PerPlayerDirection> tryConsumeNext(State state) {
  PerPlayerDirection next_directions;

  // Consume one direction from each player's queue
  for (auto& [player_id, player_queue] : state.queues) {
    if (!player_queue.empty()) {
      const Direction next = player_queue.front();
      player_queue.pop_front();
      next_directions[player_id] = next;
    }
  }

  return std::make_tuple(std::move(state), std::move(next_directions));
}

}  // namespace steering_authority
}  // namespace snake

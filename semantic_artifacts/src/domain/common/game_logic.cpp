#include "domain/common/game_logic.hpp"

#include <algorithm>
#include <iterator>
#include <set>
#include <stdexcept>
#include <utility>

#include "domain/common/players.hpp"
#include "domain/common/snake_authority.hpp"
#include "domain/common/snake_predicates.hpp"

namespace snake {

// ============================================================================
// Batch Utilities
// ============================================================================

PerPlayerAliveStates extractAliveStates(const PerPlayerSnakes& snakes) {
  PerPlayerAliveStates alive_states;
  std::transform(
      snakes.begin(), snakes.end(), std::inserter(alive_states, alive_states.begin()), [](const auto& entry) {
        return std::make_pair(entry.first, snake_authority::alive(entry.second));
      });
  return alive_states;
}

// ============================================================================
// Player Initialization
// ============================================================================

std::tuple<PerPlayerSnakes, PerPlayerScores> addPlayer(const PlayerId& player_id,
                                                       Point start_position,
                                                       Direction initial_direction,
                                                       int snake_length,
                                                       PerPlayerSnakes snakes,
                                                       PerPlayerScores scores) {
  snakes[player_id] = snake_authority::initial(start_position, initial_direction, snake_length);
  scores[player_id] = 0;
  return {std::move(snakes), std::move(scores)};
}

void requireValidStartLayout(const PerPlayerSnakes& snakes, const Board& board) {
  std::set<std::pair<int, int>> occupied;
  for (const auto& [player, snake] : snakes) {
    std::vector<Point> segments = snake_authority::tail(snake);
    segments.push_back(snake_authority::head(snake));
    for (const Point& segment : segments) {
      if (segment.x < 0 || segment.x >= board.width || segment.y < 0 || segment.y >= board.height) {
        throw std::invalid_argument{"snake of " + player + " does not lie wholly on the board"};
      }
      if (!occupied.insert({segment.x, segment.y}).second) {
        throw std::invalid_argument{"snake of " + player + " overlaps another segment"};
      }
    }
  }
}

// ============================================================================
// Snake Game Logic
// ============================================================================

PerPlayerSnakes moveSnakes(PerPlayerSnakes snakes,
                           const Board& board,
                           const FoodPositions& food_positions,
                           const PerPlayerDirection& consumed_directions) {
  for (auto& [player_id, snake] : snakes) {
    if (!snake_authority::alive(snake)) {
      continue;
    }

    const auto dir_it = consumed_directions.find(player_id);
    const Direction dir =
        (dir_it != consumed_directions.end()) ? dir_it->second : snake_authority::currentDirection(snake);

    const Point next_head = snake_authority::nextHead(snake, dir, board);
    const bool is_eating = std::find(food_positions.begin(), food_positions.end(), next_head) != food_positions.end();

    if (is_eating) {
      snake = snake_authority::grow(snake, dir, board);
    } else {
      snake = snake_authority::move(snake, dir, board);
    }
  }

  return snakes;
}

namespace {

// Appends a snake's complete body (head first) to the dropped segments
std::vector<Point> appendBody(std::vector<Point> segments, const Snake& snake) {
  segments.push_back(snake_authority::head(snake));
  segments.insert(segments.end(), snake_authority::tail(snake).begin(), snake_authority::tail(snake).end());
  return segments;
}

std::tuple<PerPlayerSnakes, CollisionEvents, std::vector<Point>> handleSelfBites(PerPlayerSnakes snakes) {
  CollisionEvents events;
  std::vector<Point> dropped_segments;
  for (auto& [player_id, snake] : snakes) {
    if (snake_authority::alive(snake) && snakeBitesItself(snake)) {
      snake = snake_authority::kill(snake);
      events.emplace_back(SelfBitten{player_id});
      dropped_segments = appendBody(std::move(dropped_segments), snake);
    }
  }
  return {snakes, events, dropped_segments};
}

}  // namespace

std::tuple<PerPlayerSnakes, CollisionEvents, std::vector<Point>> handleCollisions(PerPlayerSnakes snakes) {
  CollisionEvents events;
  std::vector<Point> dropped_segments;

  std::tie(snakes, events, dropped_segments) = handleSelfBites(snakes);

  if (snakes.size() < 2) {
    return {snakes, events, dropped_segments};
  }

  const auto it1 = snakes.find(PLAYER_A);
  const auto it2 = snakes.find(PLAYER_B);

  if (it1 == snakes.end() || it2 == snakes.end()) {
    return {snakes, events, dropped_segments};
  }

  Snake& snake_a = it1->second;
  Snake& snake_b = it2->second;

  if (!snake_authority::alive(snake_a) || !snake_authority::alive(snake_b)) {
    return {snakes, events, dropped_segments};
  }

  if (bothBiteEachOther(snake_a, snake_b)) {
    snake_a = snake_authority::kill(snake_a);
    snake_b = snake_authority::kill(snake_b);
    events.emplace_back(MutualBite{PLAYER_A, PLAYER_B});
    dropped_segments = appendBody(std::move(dropped_segments), snake_a);
    dropped_segments = appendBody(std::move(dropped_segments), snake_b);
  } else if (firstBitesSecond(snake_a, snake_b)) {
    events.emplace_back(Bitten{PLAYER_B, PLAYER_A});
    auto [new_snake, cut] = snake_authority::cutAt(snake_b, snake_authority::head(snake_a));
    snake_b = new_snake;
    dropped_segments.insert(dropped_segments.end(), cut.begin(), cut.end());
  } else if (firstBitesSecond(snake_b, snake_a)) {
    events.emplace_back(Bitten{PLAYER_A, PLAYER_B});
    auto [new_snake, cut] = snake_authority::cutAt(snake_a, snake_authority::head(snake_b));
    snake_a = new_snake;
    dropped_segments.insert(dropped_segments.end(), cut.begin(), cut.end());
  }

  return {snakes, events, dropped_segments};
}

// ============================================================================
// Food Logic
// ============================================================================

namespace {

bool containsPoint(const FoodPositions& food_positions, Point p) {
  return std::find(food_positions.begin(), food_positions.end(), p) != food_positions.end();
}

// Enforces one food item per cell
FoodPositions addFoodIfFree(FoodPositions food_positions, Point p) {
  if (!containsPoint(food_positions, p)) {
    food_positions.push_back(p);
  }
  return food_positions;
}

}  // namespace

std::optional<Point> generateRandomFoodPosition(const Board& board,
                                                const PerPlayerSnakes& snakes,
                                                const FoodPositions& food_positions,
                                                const RandomIntGeneratorFn& random_int_fn) {
  for (int attempt = 0; attempt < 100; ++attempt) {
    Point candidate{random_int_fn(0, board.width - 1), random_int_fn(0, board.height - 1)};

    const bool occupied_by_snake = std::any_of(snakes.begin(), snakes.end(), [&candidate](const auto& entry) {
      const Snake& snake = entry.second;
      const std::vector<Point>& tail = snake_authority::tail(snake);
      return snake_authority::head(snake) == candidate || std::find(tail.begin(), tail.end(), candidate) != tail.end();
    });
    const bool occupied_by_food = containsPoint(food_positions, candidate);

    if (!occupied_by_snake && !occupied_by_food) {
      return candidate;
    }
  }

  return std::nullopt;
}

FoodPositions dropSegmentsAsFood(FoodPositions food_positions, const std::vector<Point>& dropped_segments) {
  for (const Point& segment : dropped_segments) {
    food_positions = addFoodIfFree(std::move(food_positions), segment);
  }
  return food_positions;
}

std::tuple<FoodPositions, std::vector<FoodEaten>> handleFoodEating(FoodPositions food_positions,
                                                                   const PerPlayerSnakes& snakes) {
  std::vector<FoodEaten> events;
  for (const auto& [player_id, snake] : snakes) {
    if (!snake_authority::alive(snake)) {
      continue;
    }

    const auto it = std::find(food_positions.begin(), food_positions.end(), snake_authority::head(snake));

    if (it != food_positions.end()) {
      food_positions.erase(it);
      events.push_back(FoodEaten{player_id});
    }
  }

  return {std::move(food_positions), std::move(events)};
}

FoodPositions initializeFood(const RandomIntGeneratorFn& random_int_fn,
                             int count,
                             const FoodPositions& /* food_positions */,
                             const Board& board,
                             const PerPlayerSnakes& snakes) {
  return replenishFood(random_int_fn, count, {}, board, snakes);
}

FoodPositions replenishFood(const RandomIntGeneratorFn& random_int_fn,
                            int target_count,
                            FoodPositions food_positions,
                            const Board& board,
                            const PerPlayerSnakes& snakes) {
  if (food_positions.size() >= static_cast<size_t>(target_count)) {
    return food_positions;
  }

  while (food_positions.size() < static_cast<size_t>(target_count)) {
    std::optional<Point> new_food_pos = generateRandomFoodPosition(board, snakes, food_positions, random_int_fn);
    if (!new_food_pos) {
      break;  // Board too crowded: try again next step
    }
    food_positions.push_back(*new_food_pos);
  }

  return food_positions;
}

FoodPositions repositionRandomFood(const RandomIntGeneratorFn& random_int_fn,
                                   FoodPositions food_positions,
                                   const Board& board,
                                   const PerPlayerSnakes& snakes) {
  if (food_positions.empty()) {
    return food_positions;
  }

  const int food_index = random_int_fn(0, static_cast<int>(food_positions.size()) - 1);
  std::optional<Point> new_position = generateRandomFoodPosition(board, snakes, food_positions, random_int_fn);
  if (new_position) {
    food_positions[food_index] = *new_position;
  }

  return food_positions;
}

}  // namespace snake

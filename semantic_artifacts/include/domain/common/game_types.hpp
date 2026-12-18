#ifndef SNAKE_GAME_TYPES_HPP
#define SNAKE_GAME_TYPES_HPP

#include <map>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/common/snake_authority.hpp"

namespace snake {

/**
 * @brief Collision handling mode
 *
 * Determines what happens when snakes collide.
 */
enum class CollisionMode {
  BITE_REMOVE_TAIL,  // Cut tail is simply removed
  BITE_DROP_FOOD     // Cut tail segments become food items
};

// Domain type alias for snake_authority::Snake
using Snake = snake_authority::Snake;

// Type aliases for per-player game data
using PerPlayerSnakes = std::map<PlayerId, Snake>;
using PerPlayerScores = std::map<PlayerId, int>;
using PerPlayerDirection = std::map<PlayerId, Direction>;
using PerPlayerAliveStates = std::map<PlayerId, bool>;

// Type alias for food items
using FoodPositions = std::vector<Point>;

}  // namespace snake

#endif  // SNAKE_GAME_TYPES_HPP

#pragma once

#include <tuple>
#include <vector>

#include "domain/common/game_primitives.hpp"

namespace snake {
namespace snake_authority {

/**
 * Snake Authority - owns the evolution of one snake's body and life: move, grow, cut, kill, edge wrapping and
 * ignoring reverse turns
 *
 * @esa role Domain Authority
 */

/**
 * @brief Snake with guaranteed head and protected body evolution
 *
 * Represents a snake that always has at least a head.
 * The tail can be empty (snake of length 1).
 * This makes illegal states (empty snake) unrepresentable.
 *
 * All access goes through free functions:
 * - Queries provide free read access
 * - Construction and transitions protect invariants
 *
 * Note: player_id is NOT stored here - it's the key in GameState.snakes map
 */
class Snake {
 private:
  Point head_{};
  std::vector<Point> tail_;
  Direction current_direction_{};
  bool alive_{true};

  // Queries
  friend const Point& head(const Snake& s);
  friend const std::vector<Point>& tail(const Snake& s);
  friend Direction currentDirection(const Snake& s);
  friend bool alive(const Snake& s);
  friend std::size_t length(const Snake& s);

  // Construction and transitions
  friend Snake initial(Point head, Direction dir, int length);
  friend Snake move(Snake s, Direction dir, const Board& board);
  friend Snake grow(Snake s, Direction dir, const Board& board);
  friend std::tuple<Snake, std::vector<Point>> cutAt(Snake s, Point cut_point);
  friend Snake kill(Snake s);
};

// ============================================================================
// Queries
// ============================================================================

inline const Point& head(const Snake& s) { return s.head_; }
inline const std::vector<Point>& tail(const Snake& s) { return s.tail_; }
inline Direction currentDirection(const Snake& s) { return s.current_direction_; }
inline bool alive(const Snake& s) { return s.alive_; }
inline std::size_t length(const Snake& s) { return 1 + s.tail_.size(); }

/**
 * @brief Query where the head would be after one step in given direction
 *
 * Applies the same 180 degree rejection as move/grow.
 *
 * @param s Snake to query
 * @param dir Requested movement direction
 * @param board Board dimensions for wrapping
 * @return Next head position
 */
Point nextHead(const Snake& s, Direction dir, const Board& board);

// ============================================================================
// Construction and transitions
// ============================================================================

/**
 * @brief Create a snake with initial body extending backwards from head
 *
 * @param head Starting head position
 * @param dir Initial movement direction
 * @param length Total snake length (head + tail)
 * @return Newly constructed Snake
 */
Snake initial(Point head, Direction dir, int length);

/**
 * @brief Move snake one step in given direction (constant length)
 *
 * Head advances one cell (wrapped at board boundaries), tail tip removed.
 * No-op if dead.
 * If length >= 2 and dir is opposite to body-implied direction, dir is ignored
 * and the snake continues in its current direction.
 *
 * @param s Snake to move
 * @param dir Requested movement direction
 * @param board Board dimensions for wrapping
 * @return Snake after moving
 */
Snake move(Snake s, Direction dir, const Board& board);

/**
 * @brief Grow snake one step in given direction (length increases by one)
 *
 * Head advances one cell (wrapped at board boundaries), tail tip kept.
 * No-op if dead.
 * If length >= 2 and dir is opposite to body-implied direction, dir is ignored
 * and the snake continues in its current direction.
 *
 * @param s Snake to grow
 * @param dir Requested movement direction
 * @param board Board dimensions for wrapping
 * @return Snake after growing
 */
Snake grow(Snake s, Direction dir, const Board& board);

/**
 * @brief Cut snake tail at specified point
 *
 * Removes all tail segments from the cut point onwards and returns them.
 * Body stays connected after truncation.
 * If cut point is the head or not in tail, snake is unchanged and cut is empty.
 *
 * @param s Snake to cut
 * @param cut_point Point where to cut the tail
 * @return Tuple of (snake with tail cut, cut tail segments)
 */
std::tuple<Snake, std::vector<Point>> cutAt(Snake s, Point cut_point);

/**
 * @brief Kill a snake (alive -> dead, one-way transition)
 *
 * @param s Snake to kill
 * @return Dead snake
 */
Snake kill(Snake s);

}  // namespace snake_authority
}  // namespace snake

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

class Snake {
 private:
  Point head_{};
  std::vector<Point> tail_;
  Direction current_direction_{};
  bool alive_{true};

  friend const Point& head(const Snake& s);
  friend const std::vector<Point>& tail(const Snake& s);
  friend Direction currentDirection(const Snake& s);
  friend bool alive(const Snake& s);
  friend std::size_t length(const Snake& s);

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

Point nextHead(const Snake& s, Direction dir, const Board& board);

// ============================================================================
// Construction and transitions
// ============================================================================

Snake initial(Point head, Direction dir, int length);

Snake move(Snake s, Direction dir, const Board& board);

Snake grow(Snake s, Direction dir, const Board& board);

std::tuple<Snake, std::vector<Point>> cutAt(Snake s, Point cut_point);

Snake kill(Snake s);

}  // namespace snake_authority
}  // namespace snake

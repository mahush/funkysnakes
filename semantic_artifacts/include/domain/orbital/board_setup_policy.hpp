#pragma once

#include "domain/common/start_layout.hpp"

namespace snake {
namespace orbital {
namespace board_setup_policy {

/**
 * Orbital Board Setup Policy - decides the board a round is played on and how the snakes start on it
 *
 * It does not place the snakes (Arena Authority).
 *
 * @esa role Domain Policy
 */

constexpr Board BOARD{28, 28};

inline StartLayout startLayout() {
  constexpr Direction START_HEADING = Direction::RIGHT;
  constexpr int START_LENGTH = 7;
  return StartLayout{
      BOARD,
      {
          {PLAYER_A, SnakeSetup{Point{6, 11}, START_HEADING, START_LENGTH}},
          {PLAYER_B, SnakeSetup{Point{6, 16}, START_HEADING, START_LENGTH}},
      },
  };
}

}  // namespace board_setup_policy
}  // namespace orbital
}  // namespace snake

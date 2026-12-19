#pragma once

#include <chrono>

namespace snake {
namespace orbital {
namespace websocket {

/**
 * Game clock - reads real time as the host game clock: the game time that has passed since an origin, in whole
 * milliseconds
 *
 * Platform code without meaning. It asks no clock itself: whoever reads it passes the real time. Placements read the
 * same host game clock if their game clocks have the same origin.
 */
class GameClock {
 public:
  using RealTime = std::chrono::steady_clock::time_point;

  /**
   * @param origin Real time at which the game clock reads zero
   */
  explicit GameClock(RealTime origin);

  /**
   * @brief What the game clock reads at a real time
   *
   * @param real_time Real time, also one before the origin
   * @return Game time of the latest whole millisecond reached by then; negative before the origin
   */
  std::chrono::milliseconds at(RealTime real_time) const;

  /**
   * @brief The earliest real time at which the game clock reads a game time
   *
   * @param game_time Game time
   * @return Real time, so that at(realTimeOf(game_time)) is game_time, and any earlier real time reads less
   */
  RealTime realTimeOf(std::chrono::milliseconds game_time) const;

 private:
  const RealTime origin_;
};

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

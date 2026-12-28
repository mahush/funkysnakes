#pragma once

#include <asio.hpp>
#include <chrono>
#include <functional>
#include <vector>

#include "domain/orbital/identities.hpp"
#include "domain/orbital/pacing_policy.hpp"
#include "orbital_websocket/game_clock.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * @brief How late the timer fired for a step, in game time
 *
 * The Timing Assumption bounds it by the step lateness where the timer runs the host's steps, and by the timer lateness
 * where it runs a phone's opportunities.
 */
struct FiringLateness {
  StepId step;
  std::chrono::milliseconds late_by;  // From the time the step fell due to the firing; not negative

  bool operator==(const FiringLateness& other) const noexcept { return step == other.step && late_by == other.late_by; }
};

/**
 * Step timer - fires in real time at every step of a round, as the Pacing Policy times the steps from the round's
 * start, and logs how late it fired
 *
 * Platform code without meaning. It fires at the step's time or later, never earlier, and a late firing does not shift
 * the ones after it. A firing that comes after further steps fell due stands for them too: it is logged for the first
 * of them, the latest, and the timer goes on with the first step still to come. It does not fire for a step
 * after the last one it was started for.
 *
 * Everything happens on the one thread that runs the io_context, the calls included. The timer must not be destroyed
 * while its io_context may still run handlers.
 */
class StepTimer {
 public:
  // Called at each firing with what the game clock reads then
  using FireFn = std::function<void(std::chrono::milliseconds now)>;

  /**
   * @param io_context Runs the timer; must outlive it
   * @param clock Host game clock
   * @param fire_fn Called at each firing; may stop the timer
   */
  StepTimer(asio::io_context& io_context, GameClock clock, FireFn fire_fn);

  // Its pending wait refers to it: neither copied nor moved
  ~StepTimer() = default;
  StepTimer(const StepTimer&) = delete;
  StepTimer& operator=(const StepTimer&) = delete;
  StepTimer(StepTimer&&) = delete;
  StepTimer& operator=(StepTimer&&) = delete;

  /**
   * @brief Fire at every step from step 1 on; called at most once, as a timer serves one round
   *
   * @param t0 Host game clock when the round started, possibly already past
   * @param last_step The last step to fire for, not after the round's last one
   */
  void start(std::chrono::milliseconds t0, StepId last_step = pacing_policy::LAST_STEP);

  /**
   * @brief Fire no more; a stopped timer stays stopped
   */
  void stop();

  /**
   * @brief How late each firing was, oldest first
   */
  const std::vector<FiringLateness>& latenessLog() const;

 private:
  // Wait for the step's time, unless the timer is stopped or the step follows the last one to fire for
  void waitFor(StepId step);

  void fire(StepId step);

  asio::steady_timer timer_;
  const GameClock clock_;
  const FireFn fire_fn_;
  std::chrono::milliseconds t0_{0};
  StepId last_step_{pacing_policy::LAST_STEP};
  bool stopped_{false};
  std::vector<FiringLateness> lateness_log_;
};

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

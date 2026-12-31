#pragma once

#include <chrono>
#include <stdexcept>
#include <utility>

#include "domain/common/random_source.hpp"

namespace snake {
namespace orbital {
namespace game_execution_interface {

/**
 * Execution interface of Orbital Orders - declares what the game needs but no counterpart controls: randomness and time
 * passing
 *
 * @esa role Execution interface
 */

// ============================================================================
// Execution interface - supplied by whoever runs the game
// ============================================================================

struct TimeElapsed {
  std::chrono::milliseconds duration;
};

class ExecutionInterface {
 public:
  virtual ~ExecutionInterface() = default;

  /**
   * Throws std::invalid_argument if the elapsed time is negative.
   */
  virtual void elapse(const TimeElapsed& elapsed) = 0;

 protected:
  explicit ExecutionInterface(RandomIntGeneratorFn random_int_fn) : random_int_fn_{std::move(random_int_fn)} {
    if (!random_int_fn_) {
      throw std::invalid_argument{"a random number source is required"};
    }
  }

  const RandomIntGeneratorFn& randomIntFn() const { return random_int_fn_; }

 private:
  RandomIntGeneratorFn random_int_fn_;
};

}  // namespace game_execution_interface
}  // namespace orbital
}  // namespace snake

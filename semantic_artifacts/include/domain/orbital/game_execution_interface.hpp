#pragma once

#include <chrono>
#include <stdexcept>
#include <utility>

#include "domain/common/random_source.hpp"

namespace snake {
namespace orbital {
namespace game_execution_interface {

/**
 * Execution interface of Orbital Orders
 *
 * What the game needs but no counterpart controls: randomness and time passing. Whoever runs the game supplies them;
 * a test simulates both, a front end measures real time and seeds an engine. It stands beside the Domain System
 * Boundary (game_boundary.hpp), which carries the interactions with the counterparts.
 *
 * @esa role Execution interface
 */

// ============================================================================
// Execution interface - supplied by whoever runs the game
// ============================================================================

/**
 * @brief Game time has passed
 */
struct TimeElapsed {
  std::chrono::milliseconds duration;  // Not negative
};

/**
 * @brief Execution interface: what whoever runs the game supplies
 *
 * Randomness is given at construction and drawn from whenever an owner needs it, at the start as
 * well as during steps; time passing is supplied through elapse. Unlike a pure interface, it holds
 * the random source: that the game cannot exist without one is part of the contract.
 */
class ExecutionInterface {
 public:
  virtual ~ExecutionInterface() = default;

  /**
   * @brief Let game time pass
   *
   * @param elapsed Elapsed game time, not negative
   * @throws std::invalid_argument if the elapsed time is negative
   */
  virtual void elapse(const TimeElapsed& elapsed) = 0;

 protected:
  /**
   * @param random_int_fn Random number source the owners draw from
   * @throws std::invalid_argument if the random number source is empty
   */
  explicit ExecutionInterface(RandomIntGeneratorFn random_int_fn) : random_int_fn_{std::move(random_int_fn)} {
    if (!random_int_fn_) {
      throw std::invalid_argument{"a random number source is required"};
    }
  }

  /**
   * @brief Random number source given at construction
   */
  const RandomIntGeneratorFn& randomIntFn() const { return random_int_fn_; }

 private:
  RandomIntGeneratorFn random_int_fn_;
};

}  // namespace game_execution_interface
}  // namespace orbital
}  // namespace snake

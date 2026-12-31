#pragma once

#include <chrono>

#include "domain/orbital/identities.hpp"

namespace snake {
namespace orbital {
namespace pacing_policy {

/**
 * Orbital Pacing Policy - decides how often the arena steps, how long a round lasts and in which step a time of the
 * round falls
 *
 * It keeps no clock, and it does not decide when the round concludes (Round Authority).
 *
 * @esa role Domain Policy
 */

constexpr std::chrono::milliseconds STEP_INTERVAL{200};

constexpr std::chrono::minutes ROUND_TIME_LIMIT{2};

constexpr StepId LAST_STEP{static_cast<int>(ROUND_TIME_LIMIT / STEP_INTERVAL)};
static_assert(ROUND_TIME_LIMIT % STEP_INTERVAL == std::chrono::milliseconds{0}, "the time limit falls on a step");

constexpr std::chrono::milliseconds timeOfStep(StepId step) { return STEP_INTERVAL * step.value; }

constexpr StepId stepAt(std::chrono::milliseconds since_round_start) {
  if (since_round_start < std::chrono::milliseconds{0}) {
    return StepId{0};
  }
  if (since_round_start > ROUND_TIME_LIMIT) {
    return LAST_STEP;
  }
  return StepId{static_cast<int>(since_round_start / STEP_INTERVAL)};
}

}  // namespace pacing_policy
}  // namespace orbital
}  // namespace snake

#pragma once

#include <chrono>

namespace snake {
namespace orbital {
namespace platform {
namespace timing_assumption {

/**
 * Timing Assumption - every transmission reaches the host before the step it is scheduled for, and the host runs each
 * step before the next one is due
 *
 * Only under this assumption is a run expected to give the Domain Application's observations.
 *
 * @esa role Platform Assumption
 */

struct Bounds {
  std::chrono::milliseconds max_timer_lateness{0};
  std::chrono::milliseconds max_link_delay{0};
  std::chrono::milliseconds max_step_lateness{0};
};

std::chrono::milliseconds shortestTransmissionWindow();

/**
 * Admitted input: bounds none of which is negative.
 */
bool holds(const Bounds& bounds);

}  // namespace timing_assumption
}  // namespace platform
}  // namespace orbital
}  // namespace snake

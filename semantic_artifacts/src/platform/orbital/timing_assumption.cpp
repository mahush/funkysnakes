#include "platform/orbital/timing_assumption.hpp"

#include <algorithm>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"

namespace snake {
namespace orbital {
namespace platform {
namespace timing_assumption {

using std::chrono::milliseconds;

milliseconds shortestTransmissionWindow() {
  milliseconds transmission_window = milliseconds::max();
  for (const StepId opportunity : transmission_schedule_policy::opportunitiesOfRound()) {
    const StepId scheduled = transmission_schedule_policy::scheduledStepOf(opportunity);
    transmission_window =
        std::min(transmission_window, pacing_policy::timeOfStep(scheduled) - pacing_policy::timeOfStep(opportunity));
  }
  return transmission_window;
}

bool holds(const Bounds& bounds) {
  // Compared without adding the bounds, which could overflow
  const milliseconds transmission_window = shortestTransmissionWindow();
  return bounds.max_timer_lateness < transmission_window &&
         bounds.max_link_delay < transmission_window - bounds.max_timer_lateness &&
         bounds.max_step_lateness < pacing_policy::STEP_INTERVAL;
}

}  // namespace timing_assumption
}  // namespace platform
}  // namespace orbital
}  // namespace snake

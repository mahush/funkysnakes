#pragma once

#include <chrono>

namespace snake {
namespace orbital {
namespace platform {
namespace timing_assumption {

/**
 * Timing Assumption - how late the platform of the distributed Orbital realization may be for a game to go as in the
 * Domain Application
 *
 * Platform Assumption: every transmission reaches the host before the step it is scheduled for, and the host runs
 * each step before the next one is due. A phone's opportunity timer fires late by at most the timer lateness and
 * every link message arrives after at most the link delay; together they stay below the transmission window, the time
 * from an opportunity to the step its transmission is scheduled for (Pacing and Transmission Schedule Policies). The
 * host's step loop runs each step late by less than a step interval.
 *
 * A violation has a defined outcome: a transmission that arrives after its step takes part late or is superseded
 * (Transmission Participation Policy), and one that arrives after the conclusion is rejected (Phone Fact Reception
 * Authority). The game may then be another history than the Domain Application's, so a run is expected to give the
 * Domain Application's observations only under this assumption.
 *
 * @esa role Platform Assumption
 */

/**
 * @brief The largest lateness and delay of a platform's timing
 */
struct Bounds {
  std::chrono::milliseconds max_timer_lateness{0};  // An opportunity timer fires up to this much late
  std::chrono::milliseconds max_link_delay{0};      // A link message arrives up to this much after it was sent
  std::chrono::milliseconds max_step_lateness{0};   // The host's step loop runs a step up to this much late
};

/**
 * @brief The transmission window: the time from an opportunity to the step its transmission is scheduled for
 *
 * @return The shortest such time over the opportunities of a round
 */
std::chrono::milliseconds shortestTransmissionWindow();

/**
 * @brief Whether a platform's timing keeps the assumption
 *
 * Admitted input: bounds none of which is negative.
 *
 * @param bounds The largest lateness and delay of the platform's timing
 * @return True if timer lateness and link delay together stay below the transmission window and the step loop's
 *         lateness below a step interval
 */
bool holds(const Bounds& bounds);

}  // namespace timing_assumption
}  // namespace platform
}  // namespace orbital
}  // namespace snake

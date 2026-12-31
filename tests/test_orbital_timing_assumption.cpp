#include <gtest/gtest.h>

#include <chrono>

#include "domain/orbital/pacing_policy.hpp"
#include "platform/orbital/timing_assumption.hpp"

namespace snake {
namespace orbital {
namespace platform {

using std::chrono::milliseconds;
using timing_assumption::Bounds;
using timing_assumption::holds;
using timing_assumption::shortestTransmissionWindow;

/// @section timing_assumption::shortestTransmissionWindow

/// @brief A transmission is scheduled for the step after its opportunity, so the transmission window follows the step
/// interval
TEST(OrbitalTimingAssumption, OpensTransmissionWindowOfOneStepInterval) {
  // When: the transmission window is asked for
  const milliseconds transmission_window = shortestTransmissionWindow();

  // Then: it is one step interval of the Pacing Policy
  EXPECT_EQ(transmission_window, pacing_policy::STEP_INTERVAL);
}

/// @section timing_assumption::holds

TEST(OrbitalTimingAssumption, HoldsWhileTimerLatenessAndLinkDelayStayBelowTheTransmissionWindow) {
  // When: timers fire up to 80 ms late and messages take up to 110 ms, 190 ms of a 200 ms transmission window
  const bool held = holds(Bounds{milliseconds{80}, milliseconds{110}, milliseconds{0}});

  // Then: the assumption holds
  EXPECT_TRUE(held);
}

/// @brief A transmission arriving just as its step is due may be taken after the step, so the transmission window is
/// exclusive
TEST(OrbitalTimingAssumption, IsBrokenWhenTimerLatenessAndLinkDelayFillTheTransmissionWindow) {
  // When: timers fire up to 100 ms late and messages take up to 100 ms, the whole 200 ms transmission window
  const bool held = holds(Bounds{milliseconds{100}, milliseconds{100}, milliseconds{0}});

  // Then: the assumption is broken
  EXPECT_FALSE(held);
}

TEST(OrbitalTimingAssumption, IsBrokenByUnboundedLinkDelay) {
  // When: timers fire up to 1 ms late and a link message may take any time
  const bool held = holds(Bounds{milliseconds{1}, milliseconds::max(), milliseconds{0}});

  // Then: the assumption is broken
  EXPECT_FALSE(held);
}

TEST(OrbitalTimingAssumption, HoldsWhileStepLoopIsLessThanAStepIntervalLate) {
  // When: the host's step loop runs a step up to 199 ms late
  const bool held = holds(Bounds{milliseconds{0}, milliseconds{0}, milliseconds{199}});

  // Then: the assumption holds
  EXPECT_TRUE(held);
}

TEST(OrbitalTimingAssumption, IsBrokenWhenStepLoopIsAStepIntervalLate) {
  // When: the host's step loop runs a step up to 200 ms late, one step interval
  const bool held = holds(Bounds{milliseconds{0}, milliseconds{0}, milliseconds{200}});

  // Then: the assumption is broken
  EXPECT_FALSE(held);
}

}  // namespace platform
}  // namespace orbital
}  // namespace snake

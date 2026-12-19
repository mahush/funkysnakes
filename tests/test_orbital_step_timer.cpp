// Tests for the step timer. They run in real time, so they check nothing that depends on how late the machine fires.

#include <gtest/gtest.h>

#include <asio.hpp>
#include <chrono>
#include <cstddef>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "orbital_websocket/step_timer.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using std::chrono::milliseconds;

namespace {

/**
 * @brief A step timer on a game clock that reads zero when the test begins; it stops itself at a given number of ticks
 */
class StepTimerTest : public ::testing::Test {
 protected:
  StepTimerTest()
      : stop_at_tick_{0}, timer_{io_context_, GameClock{std::chrono::steady_clock::now()}, [this](milliseconds now) {
                                   ticks_.push_back(now);
                                   if (ticks_.size() == stop_at_tick_) {
                                     timer_.stop();
                                   }
                                 }} {}

  std::vector<milliseconds> ticks_;  // What the game clock read at each tick
  std::size_t stop_at_tick_;         // Zero never stops the timer
  asio::io_context io_context_;
  StepTimer timer_;
};

}  // namespace

/// @section StepTimer::start

TEST_F(StepTimerTest, FiresAtNextStepStillToComeAndNeverEarly) {
  // Given: a round whose step 1 falls due in 10 ms
  const milliseconds t0 = milliseconds{10} - pacing_policy::timeOfStep(StepId{1});
  stop_at_tick_ = 2;

  // When: the timer fires twice
  timer_.start(t0);
  io_context_.run();

  // Then: at step 1, then at the first step after that tick, neither before its time
  ASSERT_EQ(ticks_.size(), 2U);
  ASSERT_EQ(timer_.latenessLog().size(), 2U);
  const StepId second_step = timer_.latenessLog()[1].step;
  EXPECT_EQ(second_step, StepId{pacing_policy::stepAt(ticks_[0] - t0).value + 1});
  EXPECT_GE(ticks_[0], t0 + pacing_policy::timeOfStep(StepId{1}));
  EXPECT_GE(ticks_[1], t0 + pacing_policy::timeOfStep(second_step));
}

/// @brief What runs at a tick runs everything due by then, so the steps missed need no ticks of their own
TEST_F(StepTimerTest, FiresOnceForStepsThatFellDueTogether) {
  // Given: a round whose steps 1 to 3 already fell due, the third 150 ms ago
  const milliseconds t0 = -pacing_policy::timeOfStep(StepId{3}) - milliseconds{150};
  stop_at_tick_ = 2;

  // When: the timer fires twice
  timer_.start(t0);
  io_context_.run();

  // Then: the first tick is for step 1 and stands for all steps due by then, the second is for the step after them
  ASSERT_EQ(timer_.latenessLog().size(), 2U);
  EXPECT_EQ(timer_.latenessLog()[0].step, StepId{1});
  EXPECT_EQ(timer_.latenessLog()[1].step, StepId{pacing_policy::stepAt(ticks_[0] - t0).value + 1});
}

TEST_F(StepTimerTest, FiresNoMoreAfterLastStep) {
  // When: the timer runs for a round whose last step already fell due, for as long as it waits for anything
  timer_.start(-pacing_policy::timeOfStep(pacing_policy::LAST_STEP));
  io_context_.run();

  // Then: it fired once, for all its steps
  EXPECT_EQ(ticks_.size(), 1U);
}

/// @section StepTimer::stop

TEST_F(StepTimerTest, FiresNoMoreOnceStopped) {
  // Given: the timer waits for a step that already fell due
  timer_.start(-pacing_policy::timeOfStep(StepId{1}));

  // When: it is stopped before it fires
  timer_.stop();
  io_context_.run();

  // Then: it does not fire
  EXPECT_TRUE(ticks_.empty());
}

TEST_F(StepTimerTest, FiresNoMoreOnceStoppedFromItsTick) {
  // Given: the timer is stopped from within its first tick
  stop_at_tick_ = 1;

  // When: it runs for as long as it waits for anything
  timer_.start(-pacing_policy::timeOfStep(StepId{1}));
  io_context_.run();

  // Then: no tick follows the first
  EXPECT_EQ(ticks_.size(), 1U);
}

/// @section StepTimer::latenessLog

TEST_F(StepTimerTest, LogsLatenessFromTimeStepFellDue) {
  // Given: a round whose step 1 fell due 70 ms ago
  const milliseconds t0 = -pacing_policy::timeOfStep(StepId{1}) - milliseconds{70};
  stop_at_tick_ = 1;

  // When: the timer fires for it
  timer_.start(t0);
  io_context_.run();

  // Then: it logs the step with the time from its due time to the tick
  EXPECT_EQ(timer_.latenessLog(), (std::vector<StepLateness>{{StepId{1}, ticks_.front() + milliseconds{70}}}));
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

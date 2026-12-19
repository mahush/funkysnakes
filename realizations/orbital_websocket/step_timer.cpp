#include "orbital_websocket/step_timer.hpp"

#include <utility>

#include "domain/orbital/pacing_policy.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using std::chrono::milliseconds;

StepTimer::StepTimer(asio::io_context& io_context, const GameClock& clock, TickFn tick_fn)
    : timer_{io_context}, clock_{clock}, tick_fn_{std::move(tick_fn)} {}

void StepTimer::start(milliseconds t0) {
  t0_ = t0;
  waitFor(StepId{1});
}

void StepTimer::stop() {
  stopped_ = true;
  timer_.cancel();
}

const std::vector<StepLateness>& StepTimer::latenessLog() const { return lateness_log_; }

void StepTimer::waitFor(StepId step) {
  if (stopped_ || pacing_policy::LAST_STEP < step) {
    return;
  }
  timer_.expires_at(clock_.realTimeOf(t0_ + pacing_policy::timeOfStep(step)));
  timer_.async_wait([this, step](const asio::error_code& error) {
    // A wait that ended before the timer was stopped may still call without an error
    if (!error && !stopped_) {
      tick(step);
    }
  });
}

void StepTimer::tick(StepId step) {
  const milliseconds now = clock_.at(std::chrono::steady_clock::now());
  lateness_log_.push_back(StepLateness{step, now - (t0_ + pacing_policy::timeOfStep(step))});
  tick_fn_(now);
  waitFor(StepId{pacing_policy::stepAt(now - t0_).value + 1});
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

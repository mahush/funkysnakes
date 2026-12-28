#include "orbital_loopback/conformance_runs.hpp"

#include <chrono>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

#include "orbital_loopback/event_queue.hpp"

namespace snake {
namespace orbital {
namespace loopback {

using conformance::Inputs;
using conformance::Observations;

Observations playInDomainApplication(const Inputs& inputs) { return conformance::simulateDomainExecution(inputs); }

std::pair<Observations, PlatformDiagnosis> playInPlatformApplicationWithDiagnosis(const Inputs& inputs,
                                                                                  const Timing& timing) {
  LoopbackRun run = simulateLoopbackPlatform(inputs, timing, TieBreaker::seeded(timing.variation_seed));
  return {std::move(run.observations), std::move(run.diagnosis)};
}

Observations playInPlatformApplication(const Inputs& inputs, const Timing& timing) {
  return playInPlatformApplicationWithDiagnosis(inputs, timing).first;
}

bool playInPlatformApplicationInEveryOrder(const Inputs& inputs,
                                           const Timing& timing,
                                           std::size_t max_runs,
                                           const std::function<void(const Observations&)>& on_run_fn) {
  if (timing.max_timer_lateness > std::chrono::milliseconds{0} ||
      timing.max_step_lateness > std::chrono::milliseconds{0} || timing.max_link_delay > timing.min_link_delay ||
      timing.link_delay_fn) {
    throw std::invalid_argument{"every order is played only under timing that does not vary"};
  }
  TieBreaker tie_breaker = TieBreaker::following({});
  for (std::size_t run = 0; run < max_runs; ++run) {
    const LoopbackRun played = simulateLoopbackPlatform(inputs, timing, std::move(tie_breaker));
    on_run_fn(played.observations);
    std::optional<TieBreaker> next = played.tie_breaker.nextOrder();
    if (!next) {
      return true;
    }
    tie_breaker = std::move(*next);
  }
  return false;
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

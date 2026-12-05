#include "orbital_loopback/conformance_runs.hpp"

#include <optional>
#include <utility>
#include <vector>

#include "orbital_loopback/event_queue.hpp"

namespace snake {
namespace orbital {
namespace loopback {

Observations playInDomainApplication(const Inputs& inputs) { return simulateDomainExecution(inputs); }

Observations playInPlatformApplication(const Inputs& inputs, const Timing& timing) {
  TieBreaker tie_breaker = TieBreaker::seeded(timing.variation_seed);
  return simulateLoopbackPlatform(inputs, timing, tie_breaker);
}

bool playInPlatformApplicationInEveryOrder(const Inputs& inputs,
                                           const Timing& timing,
                                           std::size_t max_runs,
                                           const std::function<void(const Observations&)>& on_run_fn) {
  TieBreaker tie_breaker = TieBreaker::following({});
  for (std::size_t run = 0; run < max_runs; ++run) {
    on_run_fn(simulateLoopbackPlatform(inputs, timing, tie_breaker));
    std::optional<TieBreaker> next = tie_breaker.nextOrder();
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

#include "orbital_loopback/conformance_runs.hpp"

#include <optional>
#include <utility>
#include <vector>

#include "orbital_loopback/event_queue.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace {

// The picks for the next run of an enumeration: the given run's picks up to its last tie with an untried candidate,
// which takes the next one; empty once every tie has tried all its candidates
std::optional<std::vector<std::size_t>> picksOfNextRun(const std::vector<TieBreak>& tie_breaks) {
  std::size_t position = tie_breaks.size();
  while (position > 0 && tie_breaks[position - 1].picked + 1 >= tie_breaks[position - 1].among) {
    --position;
  }
  if (position == 0) {
    return std::nullopt;
  }
  std::vector<std::size_t> picks;
  for (std::size_t i = 0; i < position; ++i) {
    picks.push_back(tie_breaks[i].picked);
  }
  ++picks.back();
  return picks;
}

}  // namespace

Observations playInDomainApplication(const Inputs& inputs) { return simulateDomainExecution(inputs); }

Observations playInPlatformApplication(const Inputs& inputs, const Timing& timing) {
  TieBreaker tie_breaker = TieBreaker::seeded(timing.variation_seed);
  return simulateLoopbackPlatform(inputs, timing, tie_breaker);
}

bool playInPlatformApplicationInEveryOrder(const Inputs& inputs,
                                           const Timing& timing,
                                           std::size_t max_runs,
                                           const std::function<void(const Observations&)>& on_run_fn) {
  std::vector<std::size_t> picks;
  for (std::size_t run = 0; run < max_runs; ++run) {
    TieBreaker tie_breaker = TieBreaker::following(picks);
    on_run_fn(simulateLoopbackPlatform(inputs, timing, tie_breaker));
    std::optional<std::vector<std::size_t>> next = picksOfNextRun(tie_breaker.tieBreaks());
    if (!next) {
      return true;
    }
    picks = std::move(*next);
  }
  return false;
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

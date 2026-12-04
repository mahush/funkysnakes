#include "orbital_loopback/conformance_runs.hpp"

#include <algorithm>
#include <optional>
#include <utility>
#include <vector>

#include "domain/orbital/orbital_game_domain_application.hpp"
#include "orbital_loopback/event_queue.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace {

namespace app = orbital_game_domain_application;
using std::chrono::milliseconds;

// The players, one device each
const std::vector<PlayerId>& players() {
  static const std::vector<PlayerId> PLAYERS{PLAYER_A, PLAYER_B};
  return PLAYERS;
}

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

Observations playInDomainApplication(const Inputs& inputs) {
  Observations observations;
  for (const PlayerId& player : players()) {
    observations.devices[player];
  }
  ObservationsRecorder players_side{observations, true};
  app::DomainApplication reference{players_side, makeSeededRandom(inputs.random_seed)};
  reference.start(app::Start{inputs.round});

  // Time passes up to each step's time in turn, so every step has its checkpoint
  milliseconds now{0};
  auto elapse_until_fn = [&reference, &now](milliseconds until) {
    while (now < until) {
      // The next multiple of the step interval; also past the time limit, where no step falls due any more
      const milliseconds next_step =
          pacing_policy::timeOfStep(StepId{static_cast<int>(now / pacing_policy::STEP_INTERVAL) + 1});
      const milliseconds next = std::min(until, next_step);
      reference.elapse(app::TimeElapsed{next - now});
      now = next;
    }
  };
  for (const Tap& tap : tapsWithinRun(inputs)) {
    elapse_until_fn(tap.at);
    reference.submit(app::Submit{tap.player, tap.target});
  }
  elapse_until_fn(inputs.until);
  return observations;
}

Observations playInPlatformApplication(const Inputs& inputs, const Timing& timing) {
  TieBreaker tie_breaker = TieBreaker::seeded(timing.variation_seed);
  return simulateRun(inputs, timing, tie_breaker);
}

bool playInPlatformApplicationInEveryOrder(const Inputs& inputs,
                                           const Timing& timing,
                                           std::size_t max_runs,
                                           const std::function<void(const Observations&)>& on_run_fn) {
  std::vector<std::size_t> picks;
  for (std::size_t run = 0; run < max_runs; ++run) {
    TieBreaker tie_breaker = TieBreaker::following(picks);
    on_run_fn(simulateRun(inputs, timing, tie_breaker));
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

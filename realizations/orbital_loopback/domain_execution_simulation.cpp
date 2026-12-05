#include "orbital_loopback/domain_execution_simulation.hpp"

#include <algorithm>
#include <chrono>
#include <vector>

#include "domain/orbital/orbital_game_domain_application.hpp"
#include "domain/orbital/pacing_policy.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace {

namespace app = orbital_game_domain_application;
using std::chrono::milliseconds;

// The players whose device records the observations hold, as in the realization's
const std::vector<PlayerId>& players() {
  static const std::vector<PlayerId> PLAYERS{PLAYER_A, PLAYER_B};
  return PLAYERS;
}

}  // namespace

Observations simulateDomainExecution(const Inputs& inputs) {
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

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

#include "orbital_loopback/loopback_platform_simulation.hpp"

#include <algorithm>
#include <random>
#include <set>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "orbital_loopback/platform_application.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace {

using std::chrono::milliseconds;

std::string timeText(milliseconds time) { return "t=" + std::to_string(time.count()) + "ms"; }

// A link message as one line of the link log
std::string describe(const placement_link::LinkMessage& message) {
  struct MessageText {
    std::string operator()(const OrderSubmitted& submitted) const { return loopback::describe(submitted); }
    std::string operator()(const OrderTransmitted& transmitted) const { return loopback::describe(transmitted); }
    std::string operator()(const placement_link::GameStarted& started) const {
      return "game started, round " + std::to_string(started.round.value) + " at " + timeText(started.t0);
    }
    std::string operator()(const round_authority::RoundConcluded& concluded) const {
      return loopback::describe(concluded);
    }
  };
  return (message.direction == placement_link::LinkMessage::Direction::TO_HOST ? message.phone + " to host: "
                                                                               : "host to " + message.phone + ": ") +
         std::visit(MessageText{}, message.message);
}

// Engine of the lateness and delays: a stream of its own, apart from the other draws started with the same seed
std::mt19937 makeVariationEngine(unsigned variation_seed) {
  std::seed_seq seed{variation_seed, 2U};
  return std::mt19937{seed};
}

// The step of the device's fact a message carries to the host, if it carries one
std::optional<StepId> deviceFactStepOf(const placement_link::LinkMessage& message) {
  if (const auto* submitted = std::get_if<OrderSubmitted>(&message.message)) {
    return submitted->submitted_at;
  }
  if (const auto* transmitted = std::get_if<OrderTransmitted>(&message.message)) {
    return transmitted->transmitted_at;
  }
  return std::nullopt;
}

// One players' side per device, each recording what its device reports
std::map<PlayerId, std::unique_ptr<ObservationsRecorder>> makeDeviceRecorders(Observations& observations) {
  std::map<PlayerId, std::unique_ptr<ObservationsRecorder>> recorders;
  for (const PlayerId& player : playersOfRun()) {
    recorders.emplace(player, std::make_unique<ObservationsRecorder>(observations, player));
  }
  return recorders;
}

// The players' sides of the Platform Application: the host's and each device's
PlayersSides playersSidesOf(ObservationsRecorder& host,
                            const std::map<PlayerId, std::unique_ptr<ObservationsRecorder>>& devices) {
  PlayersSides sides{host, {}};
  for (const auto& [player, recorder] : devices) {
    sides.phones.emplace(player, *recorder);
  }
  return sides;
}

// The simulated platform of one run: plays the inputs and carries the link messages of the Platform Application as
// events. Each link, one per phone and direction, is an event source: it never goes back in time and keeps its order,
// so it delivers its messages in the order they were sent, each once, after a delay of its own.
class Simulation : public LinkTransport {
 public:
  Simulation(const Inputs& inputs, const Timing& timing, TieBreaker tie_breaker)
      : inputs_{inputs},
        timing_{timing},
        tie_breaker_{std::move(tie_breaker)},
        variation_{makeVariationEngine(timing.variation_seed)},
        observations_{makeObservations(playersOfRun())},
        host_players_side_{observations_, std::nullopt},
        device_players_sides_{makeDeviceRecorders(observations_)},
        shared_screen_{observations_.shared_screen, false},
        application_{playersOfRun(),
                     playersSidesOf(host_players_side_, device_players_sides_),
                     shared_screen_,
                     *this,
                     makeSeededRandom(inputs.random_seed)} {}

  std::pair<Observations, TieBreaker> run() {
    const EventSource step_loop{EventSource::Kind::STEP_LOOP, {}};
    events_.add(step_loop, START_TIME, [this] { application_.start(game_boundary::Start{inputs_.round}, START_TIME); });
    for (int step = 1; step <= pacing_policy::LAST_STEP.value; ++step) {
      const milliseconds at = pacing_policy::timeOfStep(StepId{step});
      if (at > inputs_.until) {
        break;
      }
      events_.add(
          step_loop, START_TIME + at + draw(milliseconds{0}, timing_.max_step_lateness), [this] { runHostSteps(); });
    }
    for (const PlayerId& player : playersOfRun()) {
      for (StepId opportunity : transmission_schedule_policy::opportunitiesOfRound()) {
        const milliseconds at = pacing_policy::timeOfStep(opportunity);
        if (at > inputs_.until) {
          break;
        }
        events_.add(EventSource{EventSource::Kind::TIMER, player},
                    START_TIME + at + draw(milliseconds{0}, timing_.max_timer_lateness),
                    [this, player] { application_.transmitAtDueOpportunities(player, now()); });
      }
    }
    for (const Tap& tap : tapsWithinRun(inputs_)) {
      events_.add(EventSource{EventSource::Kind::TAPS, tap.player}, START_TIME + tap.at, [this, tap] { takeTap(tap); });
    }

    // One event at a time: the queue names the candidates, the tie-breaker picks one
    while (!events_.empty()) {
      const std::vector<EventSource> candidates = events_.candidates();
      events_.runFirstEventOf(candidates[tie_breaker_.breakTie(candidates.size())]);
    }

    if (shared_screen_.latest()) {
      const StepId last = shared_screen_.lastStep();
      observations_.shared_screen.checkpoints.insert_or_assign(
          last, Checkpoint{*shared_screen_.latest(), unsettledAfter(last)});
    }
    observations_.host = application_.record();
    return {std::move(observations_), std::move(tie_breaker_)};
  }

  milliseconds now() const { return events_.now(); }

  void send(const placement_link::LinkMessage& message) override {
    const bool to_host = message.direction == placement_link::LinkMessage::Direction::TO_HOST;
    const EventSource link{to_host ? EventSource::Kind::LINK_TO_HOST : EventSource::Kind::LINK_TO_PHONE, message.phone};
    const std::optional<StepId> step = deviceFactStepOf(message);
    if (step) {
      sent(*step);
    }
    const milliseconds arrival = events_.add(link, now() + delayOf(message), [this, message, step] {
      if (step) {
        arrived(*step);
      }
      application_.deliver(message);
    });
    logLinkMessage(message, arrival);
  }

 private:
  milliseconds delayOf(const placement_link::LinkMessage& message) {
    if (timing_.link_delay_fn) {
      if (std::optional<milliseconds> delay = timing_.link_delay_fn(message)) {
        return *delay;
      }
    }
    return draw(timing_.min_link_delay, timing_.max_link_delay);
  }

  // Log a link message: when it was sent and when it will be delivered
  void logLinkMessage(const placement_link::LinkMessage& message, milliseconds arrival) {
    observations_.link_log.push_back(timeText(now()) + " sent, " + timeText(arrival) +
                                     " delivered: " + describe(message));
  }

  // A device's fact left for the host, or reached it
  void sent(StepId step) { in_flight_.insert(step.value); }

  void arrived(StepId step) {
    in_flight_.erase(in_flight_.find(step.value));
    arrived_.push_back(step);
  }

  milliseconds draw(milliseconds min, milliseconds max) {
    if (max <= min) {
      return min;
    }
    return milliseconds{std::uniform_int_distribution<long long>{min.count(), max.count()}(variation_)};
  }

  void runHostSteps() {
    const StepId before = shared_screen_.lastStep();
    const std::optional<game_boundary::Views> views_before = shared_screen_.latest();
    std::vector<StepId> unsettled = unsettledAfter(before);
    application_.runDueSteps(now() + timing_.step_clock_ahead);
    if (shared_screen_.lastStep() != before && views_before) {
      observations_.shared_screen.checkpoints.insert_or_assign(before, Checkpoint{*views_before, std::move(unsettled)});
    }
  }

  void takeTap(const Tap& tap) { application_.submit(tap.player, tap.target, now()); }

  // Steps of the facts in flight, and of those arrived although from a step after the given one
  std::vector<StepId> unsettledAfter(StepId step) const {
    std::vector<StepId> unsettled;
    for (int in_flight : in_flight_) {
      unsettled.push_back(StepId{in_flight});
    }
    for (StepId arrived : arrived_) {
      if (arrived > step) {
        unsettled.push_back(arrived);
      }
    }
    return unsettled;
  }

  const Inputs& inputs_;
  const Timing timing_;  // A copy, so state a delay hook holds by value starts afresh in every run
  TieBreaker tie_breaker_;
  std::mt19937 variation_;  // Lateness and delays
  EventQueue events_;
  std::multiset<int> in_flight_;  // Steps of the devices' facts in flight
  std::vector<StepId> arrived_;   // Steps of the devices' facts that reached the host

  Observations observations_;
  ObservationsRecorder host_players_side_;                                           // What the host reports there
  std::map<PlayerId, std::unique_ptr<ObservationsRecorder>> device_players_sides_;  // What each device reports there
  SharedScreenRecorder shared_screen_;
  PlatformApplication application_;
};

}  // namespace

bool keepsTimingContract(const Inputs& inputs, const Timing& timing) {
  const milliseconds zero{0};
  const std::vector<Tap> taps = tapsWithinRun(inputs);
  const bool taps_after_start_arrives =
      std::all_of(taps.begin(), taps.end(), [&timing](const Tap& tap) { return tap.at > timing.max_link_delay; });
  return timing.max_timer_lateness >= zero && timing.max_step_lateness >= zero && timing.min_link_delay >= zero &&
         timing.min_link_delay <= timing.max_link_delay &&
         timing.max_timer_lateness + timing.max_link_delay < pacing_policy::STEP_INTERVAL &&
         timing.max_step_lateness < pacing_policy::STEP_INTERVAL && !timing.link_delay_fn &&
         timing.step_clock_ahead == zero && taps_after_start_arrives;
}

std::pair<Observations, TieBreaker> simulateLoopbackPlatform(const Inputs& inputs,
                                                             const Timing& timing,
                                                             TieBreaker tie_breaker) {
  return Simulation{inputs, timing, std::move(tie_breaker)}.run();
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

#include "orbital_loopback/loopback_platform_simulation.hpp"

#include <algorithm>
#include <deque>
#include <map>
#include <random>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "orbital_conformance/uniform_int.hpp"
#include "orbital_loopback/platform_application.hpp"
#include "platform/orbital/timing_assumption.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace {

using conformance::Inputs;
using conformance::Observations;
using conformance::ObservationsRecorder;
using conformance::playersOfRun;
using conformance::SharedScreenRecorder;
using conformance::Tap;
using std::chrono::milliseconds;
namespace placement_link = placements::placement_link;
namespace timing_assumption = platform::timing_assumption;

std::string timeText(milliseconds time) { return "t=" + std::to_string(time.count()) + "ms"; }

// A link message as one line of the link log
std::string describe(const placement_link::LinkMessage& message) {
  struct MessageText {
    std::string operator()(const OrderSubmitted& submitted) const { return conformance::describe(submitted); }
    std::string operator()(const OrderTransmitted& transmitted) const { return conformance::describe(transmitted); }
    std::string operator()(const placement_link::GameStarted& started) const {
      return "game started, round " + std::to_string(started.round.value) + " at " + timeText(started.t0);
    }
    std::string operator()(const game_boundary::Start& start) const {
      return "start of " + start.player + ", round " + std::to_string(start.round.value);
    }
    std::string operator()(const game_boundary::StartRejected& rejected) const {
      return conformance::describe(rejected);
    }
    std::string operator()(const game_boundary::HandoverOutlookView& view) const { return conformance::describe(view); }
    std::string operator()(const game_boundary::FoodView& view) const { return conformance::describe(view); }
    std::string operator()(const round_authority::RoundConcluded& concluded) const {
      return conformance::describe(concluded);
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
        observations_{conformance::makeObservations(playersOfRun())},
        players_sides_{conformance::makePlayersRecorders(observations_, playersOfRun())},
        shared_screen_{observations_.shared_screen},
        application_{playersOfRun(),
                     conformance::playersSidesOf(players_sides_),
                     shared_screen_,
                     *this,
                     conformance::makeSeededRandom(inputs.random_seed)} {}

  LoopbackRun run() {
    events_.add(EventSource{EventSource::Kind::TAPS, inputs_.starter}, START_TIME, [this] {
      elapseToNow();
      application_.start(game_boundary::Start{inputs_.starter, inputs_.round});
    });

    // One event at a time: the queue names the candidates, the arrival of a view that changes nothing else the phone
    // does goes first, else the tie-breaker picks
    while (!events_.empty()) {
      const std::vector<EventSource> candidates = events_.candidates();
      const auto view = std::find_if(candidates.begin(), candidates.end(), [this](const EventSource& source) {
        return deliversViewFirst(source);
      });
      events_.runFirstEventOf(view != candidates.end() ? *view : candidates[tie_breaker_.breakTie(candidates.size())]);
    }

    diagnosis_.host = application_.record();
    return LoopbackRun{std::move(observations_), std::move(diagnosis_), std::move(tie_breaker_)};
  }

  milliseconds now() const { return events_.now(); }

  void send(const placement_link::LinkMessage& message) override {
    if (const auto* started = std::get_if<placement_link::GameStarted>(&message.message);
        (started != nullptr) && !scheduled_) {
      scheduleGameFrom(started->t0);
    }
    const bool to_host = message.direction == placement_link::LinkMessage::Direction::TO_HOST;
    const EventSource link{to_host ? EventSource::Kind::LINK_TO_HOST : EventSource::Kind::LINK_TO_PHONE, message.phone};
    if (!to_host) {
      carries_view_[message.phone].push_back(
          std::holds_alternative<game_boundary::HandoverOutlookView>(message.message) ||
          std::holds_alternative<game_boundary::FoodView>(message.message));
    }
    const LinkId link_id{message.phone, message.direction};
    const std::size_t position = diagnosis_.links[link_id].sent++;
    const milliseconds arrival =
        events_.add(link, now() + delayOf(message), [this, message, to_host, link_id, position] {
          if (!to_host) {
            carries_view_[message.phone].pop_front();
          }
          diagnosis_.links[link_id].delivered.push_back(position);
          elapseToNow();
          application_.deliver(message);
        });
    logLinkMessage(message, arrival);
  }

 private:
  // The host started the game at t0: the step loop, the phones' timers and the players' taps are timed from it
  void scheduleGameFrom(milliseconds t0) {
    scheduled_ = true;
    t0_ = t0;
    const EventSource step_loop{EventSource::Kind::STEP_LOOP, {}};
    for (int step = 1; step <= pacing_policy::LAST_STEP.value; ++step) {
      const milliseconds at = pacing_policy::timeOfStep(StepId{step});
      if (at > inputs_.until) {
        break;
      }
      events_.add(step_loop, t0 + at + draw(milliseconds{0}, timing_.max_step_lateness), [this] { runHostSteps(); });
    }
    for (const PlayerId& player : playersOfRun()) {
      for (const StepId opportunity : transmission_schedule_policy::opportunitiesOfRound()) {
        const milliseconds at = pacing_policy::timeOfStep(opportunity);
        if (at > inputs_.until) {
          break;
        }
        events_.add(EventSource{EventSource::Kind::TIMER, player},
                    t0 + at + draw(milliseconds{0}, timing_.max_timer_lateness),
                    [this, player] { application_.transmitAtDueOpportunities(player, now()); });
      }
    }
    for (const Tap& tap : conformance::tapsWithinRun(inputs_)) {
      events_.add(EventSource{EventSource::Kind::TAPS, tap.player}, t0 + tap.at, [this, tap] { takeTap(tap); });
    }
  }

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
    diagnosis_.link_log.push_back(timeText(now()) + " sent, " + timeText(arrival) + " delivered: " + describe(message));
  }

  milliseconds draw(milliseconds min, milliseconds max) {
    if (max <= min) {
      return min;
    }
    return milliseconds{conformance::uniformInt(variation_, min.count(), max.count())};
  }

  void runHostSteps() { application_.runDueSteps(now() + timing_.step_clock_ahead); }

  void takeTap(const Tap& tap) {
    elapseToNow();
    application_.submit(game_boundary::Submit{tap.player, tap.target});
  }

  // Let the game time pass that the Platform Application's host game clock is behind the simulated time
  void elapseToNow() {
    application_.elapse(game_execution_interface::TimeElapsed{now() - elapsed_});
    elapsed_ = now();
  }

  // Whether the source is a host's link to a phone whose next message carries a handover outlook or a food view
  bool deliversViewFirst(const EventSource& source) const {
    if (source.kind != EventSource::Kind::LINK_TO_PHONE) {
      return false;
    }
    const auto link = carries_view_.find(source.player);
    return link != carries_view_.end() && !link->second.empty() && link->second.front();
  }

  const Inputs& inputs_;
  const Timing timing_;  // A copy, so state a delay hook holds by value starts afresh in every run
  TieBreaker tie_breaker_;
  std::mt19937 variation_;  // Lateness and delays
  EventQueue events_;
  milliseconds t0_{0};  // Host game clock when the host started the game
  // Per host's link to a phone, of each message in flight in the order sent: whether it carries a handover outlook or
  // a food view
  std::map<PlayerId, std::deque<bool>> carries_view_;
  milliseconds elapsed_{0};  // Game time supplied to the Platform Application so far
  bool scheduled_{false};    // Whether the game is timed from the host's start

  Observations observations_;
  PlatformDiagnosis diagnosis_;
  std::map<PlayerId, std::unique_ptr<ObservationsRecorder>> players_sides_;  // Each phone's player's side
  SharedScreenRecorder shared_screen_;
  PlatformApplication application_;
};

}  // namespace

bool keepsTimingContract(const Inputs& inputs, const Timing& timing) {
  const milliseconds zero{0};
  const std::vector<Tap> taps = conformance::tapsWithinRun(inputs);
  const bool taps_after_start_arrives =
      std::all_of(taps.begin(), taps.end(), [&timing](const Tap& tap) { return tap.at > timing.max_link_delay; });
  const bool well_formed = timing.max_timer_lateness >= zero && timing.max_step_lateness >= zero &&
                           timing.min_link_delay >= zero && timing.min_link_delay <= timing.max_link_delay;
  return well_formed &&
         timing_assumption::holds(
             timing_assumption::Bounds{timing.max_timer_lateness, timing.max_link_delay, timing.max_step_lateness}) &&
         !timing.link_delay_fn && timing.step_clock_ahead == zero && taps_after_start_arrives;
}

LoopbackRun simulateLoopbackPlatform(const Inputs& inputs, const Timing& timing, TieBreaker tie_breaker) {
  return Simulation{inputs, timing, std::move(tie_breaker)}.run();
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

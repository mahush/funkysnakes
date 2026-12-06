#include "orbital_loopback/loopback_platform_simulation.hpp"

#include <algorithm>
#include <deque>
#include <map>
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
    std::string operator()(const game_boundary::Start& start) const {
      return "start of " + start.player + ", round " + std::to_string(start.round.value);
    }
    std::string operator()(const game_boundary::StartRejected& rejected) const { return loopback::describe(rejected); }
    std::string operator()(const placement_link::HandoverProspectUpdated& updated) const {
      return updated.prospect ? "handover prospect " + loopback::describe(*updated.prospect)
                              : std::string{"no handover prospect"};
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
        players_sides_{makePlayersRecorders(observations_, playersOfRun())},
        shared_screen_{observations_.shared_screen, false},
        application_{playersOfRun(),
                     playersSidesOf(players_sides_),
                     shared_screen_,
                     *this,
                     makeSeededRandom(inputs.random_seed)} {}

  std::pair<Observations, TieBreaker> run() {
    events_.add(EventSource{EventSource::Kind::TAPS, inputs_.starter}, START_TIME, [this] {
      elapseToNow();
      application_.start(game_boundary::Start{inputs_.starter, inputs_.round});
    });

    // One event at a time: the queue names the candidates, a prospect's arrival goes first, else the tie-breaker picks
    while (!events_.empty()) {
      const std::vector<EventSource> candidates = events_.candidates();
      auto prospect = std::find_if(candidates.begin(), candidates.end(), [this](const EventSource& source) {
        return deliversProspectFirst(source);
      });
      events_.runFirstEventOf(prospect != candidates.end() ? *prospect
                                                           : candidates[tie_breaker_.breakTie(candidates.size())]);
    }

    if (shared_screen_.latest()) {
      const StepId last = shared_screen_.lastStep();
      observations_.shared_screen.checkpoints.insert_or_assign(
          last, Checkpoint{*shared_screen_.latest(), unsettledAfter(last)});
    }
    for (auto& [player, device] : observations_.devices) {
      for (auto& [step, checkpoint] : device.checkpoints) {
        checkpoint.unsettled = unsettledViewOf(player, step);
      }
    }
    observations_.host = application_.record();
    return {std::move(observations_), std::move(tie_breaker_)};
  }

  milliseconds now() const { return events_.now(); }

  void send(const placement_link::LinkMessage& message) override {
    if (const auto* started = std::get_if<placement_link::GameStarted>(&message.message); started && !scheduled_) {
      scheduleGameFrom(started->t0);
    }
    const bool to_host = message.direction == placement_link::LinkMessage::Direction::TO_HOST;
    const EventSource link{to_host ? EventSource::Kind::LINK_TO_HOST : EventSource::Kind::LINK_TO_PHONE, message.phone};
    const std::optional<StepId> step = deviceFactStepOf(message);
    if (step) {
      sent(*step);
    }
    if (!to_host) {
      carries_prospect_[message.phone].push_back(
          std::holds_alternative<placement_link::HandoverProspectUpdated>(message.message));
    }
    std::optional<std::size_t> prospect;
    if (std::holds_alternative<placement_link::HandoverProspectUpdated>(message.message) ||
        std::holds_alternative<placement_link::GameStarted>(message.message)) {
      prospect = prospects_[message.phone].size();
      prospects_[message.phone].push_back(ProspectSent{shared_screen_.lastStep(), std::nullopt});
    }
    const milliseconds arrival = events_.add(link, now() + delayOf(message), [this, message, step, prospect, to_host] {
      if (!to_host) {
        carries_prospect_[message.phone].pop_front();
      }
      if (step) {
        arrived(*step);
      }
      if (prospect) {
        prospects_[message.phone][*prospect].arrived_at = now();
        timedInputOf(message.phone);
      }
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
      for (StepId opportunity : transmission_schedule_policy::opportunitiesOfRound()) {
        const milliseconds at = pacing_policy::timeOfStep(opportunity);
        if (at > inputs_.until) {
          break;
        }
        events_.add(EventSource{EventSource::Kind::TIMER, player},
                    t0 + at + draw(milliseconds{0}, timing_.max_timer_lateness),
                    [this, player] {
                      timedInputOf(player);
                      application_.transmitAtDueOpportunities(player, now());
                    });
      }
    }
    for (const Tap& tap : tapsWithinRun(inputs_)) {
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

  void takeTap(const Tap& tap) {
    timedInputOf(tap.player);
    elapseToNow();
    application_.submit(game_boundary::Submit{tap.player, tap.target});
  }

  // Let the game time pass that the Platform Application's host game clock is behind the simulated time
  void elapseToNow() {
    application_.elapse(game_execution_interface::TimeElapsed{now() - elapsed_});
    elapsed_ = now();
  }

  // Whether the source is a host's link to a phone whose next message carries a handover prospect
  bool deliversProspectFirst(const EventSource& source) const {
    if (source.kind != EventSource::Kind::LINK_TO_PHONE) {
      return false;
    }
    auto link = carries_prospect_.find(source.player);
    return link != carries_prospect_.end() && !link->second.empty() && link->second.front();
  }

  // A device takes an input that comes with its reading of the host game clock, now, after which it may report a view
  void timedInputOf(const PlayerId& phone) {
    if (scheduled_) {
      last_timed_input_[phone][pacing_policy::stepAt(now() - t0_)] = now();
    }
  }

  // Steps that leave the device's last view of the given step unsettled: those of the devices' facts unsettled at the
  // host's checkpoint of the step, and the next step if the device had then not yet learned the last prospect the host
  // told before the next step, or already learned one told after it
  std::vector<StepId> unsettledViewOf(const PlayerId& phone, StepId step) const {
    std::vector<StepId> unsettled;
    if (auto checkpoint = observations_.shared_screen.checkpoints.find(step);
        checkpoint != observations_.shared_screen.checkpoints.end()) {
      unsettled = checkpoint->second.unsettled;
    }
    const milliseconds last_input = last_timed_input_.at(phone).at(step);
    std::optional<ProspectSent> last_told;
    bool later_learned = false;
    if (auto prospects = prospects_.find(phone); prospects != prospects_.end()) {
      for (const ProspectSent& sent : prospects->second) {
        if (sent.host_step <= step) {
          last_told = sent;
        } else if (sent.arrived_at && *sent.arrived_at <= last_input) {
          later_learned = true;
        }
      }
    }
    const bool last_told_learned = !last_told || (last_told->arrived_at && *last_told->arrived_at <= last_input);
    if (!last_told_learned || later_learned) {
      unsettled.push_back(StepId{step.value + 1});
    }
    return unsettled;
  }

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
  milliseconds t0_{0};            // Host game clock when the host started the game
  // A prospect the host told a device, with the start or later: the last step the host had run then, and when it
  // reached the device
  struct ProspectSent {
    StepId host_step;
    std::optional<milliseconds> arrived_at;
  };
  std::map<PlayerId, std::vector<ProspectSent>> prospects_;  // Per device, in the order told
  // Per host's link to a phone, of each message in flight in the order sent: whether it carries a handover prospect
  std::map<PlayerId, std::deque<bool>> carries_prospect_;
  // Per device and step: the latest time in the step the device took an input with its clock reading
  std::map<PlayerId, std::map<StepId, milliseconds>> last_timed_input_;
  milliseconds elapsed_{0};  // Game time supplied to the Platform Application so far
  bool scheduled_{false};    // Whether the game is timed from the host's start

  Observations observations_;
  std::map<PlayerId, std::unique_ptr<ObservationsRecorder>> players_sides_;  // Each device's player's side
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

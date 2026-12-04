#include "orbital_loopback/simulated_driver.hpp"

#include <algorithm>
#include <iterator>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <utility>

#include "domain/common/random_source.hpp"
#include "domain/orbital/orbital_game_domain_application.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "orbital_loopback/event_queue.hpp"
#include "orbital_loopback/host_composition.hpp"
#include "orbital_loopback/phone_composition.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace {

namespace app = orbital_game_domain_application;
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

// The players, one device each
const std::vector<PlayerId>& players() {
  static const std::vector<PlayerId> PLAYERS{PLAYER_A, PLAYER_B};
  return PLAYERS;
}

// Random source drawn from a seeded engine, so the realization and the Domain Application draw the same numbers
RandomIntGeneratorFn makeSeededRandom(unsigned seed) {
  auto engine = std::make_shared<std::mt19937>(seed);
  return [engine](int min, int max) { return std::uniform_int_distribution<int>{min, max}(*engine); };
}

// Engine of the lateness and delays: a stream of its own, apart from the other draws started with the same seed
std::mt19937 makeVariationEngine(unsigned variation_seed) {
  std::seed_seq seed{variation_seed, 2U};
  return std::mt19937{seed};
}

// The taps a run plays, in time order: those up to the time it lasts; taps at the same time keep the order of the
// inputs
std::vector<Tap> tapsWithinRun(const Inputs& inputs) {
  std::vector<Tap> taps;
  std::copy_if(inputs.taps.begin(), inputs.taps.end(), std::back_inserter(taps), [&inputs](const Tap& tap) {
    return tap.at <= inputs.until;
  });
  std::stable_sort(taps.begin(), taps.end(), [](const Tap& lhs, const Tap& rhs) { return lhs.at < rhs.at; });
  return taps;
}

PlayerId playerOf(const game_boundary::SubmissionOutcome& outcome) {
  return std::visit([](const auto& item) { return item.player; }, outcome);
}

// The players' side of a run: writes what the game reports into observations
class ObservationsRecorder : public game_boundary::PlayersEndOutbound {
 public:
  // checkpoints: whether every views report becomes the checkpoint of the last step that ran
  ObservationsRecorder(Observations& observations, bool checkpoints)
      : observations_{observations}, checkpoints_{checkpoints} {}

  void startRejected(const game_boundary::StartRejected& /*rejected*/) override {}

  void submissionOutcome(const game_boundary::SubmissionOutcome& outcome) override {
    observations_.devices[playerOf(outcome)].outcomes.push_back(outcome);
  }

  void orderSubmitted(const OrderSubmitted& submitted) override {
    observations_.devices[submitted.player].submitted.push_back(submitted);
  }

  void stepReported(const game_boundary::StepReport& step) override { observations_.steps.push_back(step); }

  void orderTransmitted(const OrderTransmitted& transmitted) override {
    observations_.devices[transmitted.player].transmitted.push_back(transmitted);
  }

  void ordersEndedWithRound(const ArenaEvents& events) override { observations_.ended_with_round.push_back(events); }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    observations_.conclusions.push_back(concluded);
  }

  void viewsUpdated(const game_boundary::Views& views) override {
    latest_ = views;
    if (checkpoints_) {
      observations_.checkpoints.insert_or_assign(lastStep(), Checkpoint{views, {}});
    }
  }

  // The last step that was reported, step 0 before any
  StepId lastStep() const { return observations_.steps.empty() ? StepId{0} : observations_.steps.back().step; }

  const std::optional<game_boundary::Views>& latest() const { return latest_; }

 private:
  Observations& observations_;
  const bool checkpoints_;
  std::optional<game_boundary::Views> latest_;
};

// ----------------------------------------------------------------------------
// Simulation of the loopback realization
// ----------------------------------------------------------------------------

class Simulation;

// One direction of a placement link: delivers each message once, after its delay. As an event source it never goes
// back in time and keeps its order, so it delivers the messages in the order they were sent.
class SimulatedLink {
 public:
  SimulatedLink(Simulation& simulation, EventSource source) : simulation_{simulation}, source_{std::move(source)} {}

  // Send a message; deliver_fn runs when it arrives
  void send(const placement_link::LinkMessage& message, std::function<void()> deliver_fn);

 private:
  Simulation& simulation_;
  const EventSource source_;
};

// A phone's end of its link to the host
class Uplink : public placement_link::PhoneToHost {
 public:
  Uplink(Simulation& simulation, PlayerId phone)
      : simulation_{simulation},
        phone_{std::move(phone)},
        link_{simulation, EventSource{EventSource::Kind::LINK_TO_HOST, phone_}} {}

  void forward(const OrderSubmitted& submitted) override;
  void forward(const OrderTransmitted& transmitted) override;

  // Connect the link to the host; before every message
  void connect(HostComposition& host) { host_ = &host; }

 private:
  Simulation& simulation_;
  PlayerId phone_;
  SimulatedLink link_;
  HostComposition* host_{nullptr};
};

// The host's end of its link to a phone
class Downlink : public placement_link::HostToPhone {
 public:
  Downlink(Simulation& simulation, PlayerId phone_id, PhoneComposition& phone)
      : phone_id_{std::move(phone_id)},
        phone_{phone},
        link_{simulation, EventSource{EventSource::Kind::LINK_TO_PHONE, phone_id_}} {}

  void gameStarted(const placement_link::GameStarted& started) override {
    link_.send(placement_link::LinkMessage{phone_id_, placement_link::LinkMessage::Direction::TO_PHONE, started},
               [this, started] { phone_.gameStarted(started); });
  }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    link_.send(placement_link::LinkMessage{phone_id_, placement_link::LinkMessage::Direction::TO_PHONE, concluded},
               [this, concluded] { phone_.concluded(concluded); });
  }

 private:
  PlayerId phone_id_;
  PhoneComposition& phone_;
  SimulatedLink link_;
};

class Simulation {
 public:
  Simulation(const Inputs& inputs, const Timing& timing, TieBreaker& tie_breaker)
      : inputs_{inputs},
        timing_{timing},
        tie_breaker_{tie_breaker},
        variation_{makeVariationEngine(timing.variation_seed)},
        players_side_{observations_, false} {
    std::vector<std::reference_wrapper<placement_link::HostToPhone>> downlinks;
    for (const PlayerId& player : players()) {
      observations_.devices[player];
      uplinks_[player] = std::make_unique<Uplink>(*this, player);
      phones_[player] = std::make_unique<PhoneComposition>(player, players_side_, *uplinks_[player]);
      downlinks_[player] = std::make_unique<Downlink>(*this, player, *phones_[player]);
      downlinks.emplace_back(*downlinks_[player]);
    }
    host_ =
        std::make_unique<HostComposition>(players_side_, std::move(downlinks), makeSeededRandom(inputs.random_seed));
    for (auto& [player, uplink] : uplinks_) {
      uplink->connect(*host_);
    }
  }

  Observations run() {
    const EventSource step_loop{EventSource::Kind::STEP_LOOP, {}};
    events_.add(step_loop, START_TIME, [this] { host_->start(game_boundary::Start{inputs_.round}, START_TIME); });
    for (int step = 1; step <= pacing_policy::LAST_STEP.value; ++step) {
      const milliseconds at = pacing_policy::timeOfStep(StepId{step});
      if (at > inputs_.until) {
        break;
      }
      events_.add(
          step_loop, START_TIME + at + draw(milliseconds{0}, timing_.max_step_lateness), [this] { runHostSteps(); });
    }
    for (const PlayerId& player : players()) {
      for (StepId opportunity : transmission_schedule_policy::opportunitiesOfRound()) {
        const milliseconds at = pacing_policy::timeOfStep(opportunity);
        if (at > inputs_.until) {
          break;
        }
        events_.add(EventSource{EventSource::Kind::TIMER, player},
                    START_TIME + at + draw(milliseconds{0}, timing_.max_timer_lateness),
                    [this, player] { phones_.at(player)->transmitAtDueOpportunities(now()); });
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

    if (players_side_.latest()) {
      const StepId last = players_side_.lastStep();
      observations_.checkpoints.insert_or_assign(last, Checkpoint{*players_side_.latest(), unsettledAfter(last)});
    }
    observations_.host = host_->record();
    return std::move(observations_);
  }

  milliseconds now() const { return events_.now(); }

  // File an event of a source; returns the time it happens at
  milliseconds add(const EventSource& source, milliseconds at, std::function<void()> action_fn) {
    return events_.add(source, at, std::move(action_fn));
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

 private:
  milliseconds draw(milliseconds min, milliseconds max) {
    if (max <= min) {
      return min;
    }
    return milliseconds{std::uniform_int_distribution<long long>{min.count(), max.count()}(variation_)};
  }

  void runHostSteps() {
    const StepId before = players_side_.lastStep();
    const std::optional<game_boundary::Views> views_before = players_side_.latest();
    std::vector<StepId> unsettled = unsettledAfter(before);
    host_->runDueSteps(now() + timing_.step_clock_ahead);
    if (players_side_.lastStep() != before && views_before) {
      observations_.checkpoints.insert_or_assign(before, Checkpoint{*views_before, std::move(unsettled)});
    }
  }

  void takeTap(const Tap& tap) { phones_.at(tap.player)->submit(tap.target, now()); }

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
  TieBreaker& tie_breaker_;
  std::mt19937 variation_;  // Lateness and delays
  EventQueue events_;
  std::multiset<int> in_flight_;  // Steps of the devices' facts in flight
  std::vector<StepId> arrived_;   // Steps of the devices' facts that reached the host

  Observations observations_;
  ObservationsRecorder players_side_;
  std::map<PlayerId, std::unique_ptr<Uplink>> uplinks_;
  std::map<PlayerId, std::unique_ptr<PhoneComposition>> phones_;
  std::map<PlayerId, std::unique_ptr<Downlink>> downlinks_;
  std::unique_ptr<HostComposition> host_;
};

void SimulatedLink::send(const placement_link::LinkMessage& message, std::function<void()> deliver_fn) {
  const milliseconds arrival =
      simulation_.add(source_, simulation_.now() + simulation_.delayOf(message), std::move(deliver_fn));
  simulation_.logLinkMessage(message, arrival);
}

void Uplink::forward(const OrderSubmitted& submitted) {
  simulation_.sent(submitted.submitted_at);
  link_.send(placement_link::LinkMessage{phone_, placement_link::LinkMessage::Direction::TO_HOST, submitted},
             [this, submitted] {
               simulation_.arrived(submitted.submitted_at);
               host_->forward(submitted);
             });
}

void Uplink::forward(const OrderTransmitted& transmitted) {
  simulation_.sent(transmitted.transmitted_at);
  link_.send(placement_link::LinkMessage{phone_, placement_link::LinkMessage::Direction::TO_HOST, transmitted},
             [this, transmitted] {
               simulation_.arrived(transmitted.transmitted_at);
               host_->forward(transmitted);
             });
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

Observations playOverSimulatedLoopback(const Inputs& inputs, const Timing& timing) {
  TieBreaker tie_breaker = TieBreaker::seeded(timing.variation_seed);
  return Simulation{inputs, timing, tie_breaker}.run();
}

bool playInEveryOrderOverSimulatedLoopback(const Inputs& inputs,
                                           const Timing& timing,
                                           std::size_t max_runs,
                                           const std::function<void(const Observations&)>& on_run_fn) {
  std::vector<std::size_t> picks;
  for (std::size_t run = 0; run < max_runs; ++run) {
    TieBreaker tie_breaker = TieBreaker::following(picks);
    on_run_fn(Simulation{inputs, timing, tie_breaker}.run());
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

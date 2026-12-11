#include "domain/orbital/round_authority.hpp"

#include <algorithm>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "round_authority_mechanics.hpp"

namespace snake {
namespace orbital {
namespace round_authority {

namespace {

// An ended order's held points are banked or dropped as the Scoring Policy decides for its end reason
Scores settleOrder(Scores scores, const PlayerId& player, OrderNumber order, EndReason reason) {
  std::optional<int> held;
  std::tie(scores, held) = mechanics::takeHeld(std::move(scores), player, order);
  if (!held) {
    return scores;
  }
  switch (scoring_policy::settlementOf(reason)) {
    case scoring_policy::Settlement::BANK:
      return mechanics::applyEffect(std::move(scores), scoring_policy::Bank{player, *held});
    case scoring_policy::Settlement::DROP:
      return scores;
  }
  return scores;
}

// Score a step's events in order: food collected during an order is held before a later ending of
// that order in the same step settles it
Scores scoreEvents(Scores scores, const ArenaEvents& events) {
  for (const ArenaEvent& event : events) {
    if (const auto* ended = std::get_if<OrderEnded>(&event)) {
      scores = settleOrder(std::move(scores), ended->player, ended->order, ended->reason);
      continue;
    }
    for (const scoring_policy::PointEffect& effect : scoring_policy::effectsOf(event)) {
      scores = mechanics::applyEffect(std::move(scores), effect);
    }
  }
  return scores;
}

// Conclusion ends the round: every order still holding points ends with it
Scores settleAtConclusion(Scores scores) {
  for (const auto& [player, order] : mechanics::heldOrders(scores)) {
    scores = settleOrder(std::move(scores), player, order, EndReason::ROUND_ENDED);
  }
  return scores;
}

// The round is over with the Pacing Policy's last step or when no snake is alive any more
bool roundIsOver(StepId now, const std::set<PlayerId>& alive) {
  return now >= pacing_policy::LAST_STEP || alive.empty();
}

// Highest banked score wins; equal highest scores draw
Result decideResult(const PerPlayerScores& banked) {
  std::optional<PlayerId> leader;
  bool tied = false;
  for (const auto& [player, score] : banked) {
    if (!leader || score > banked.at(*leader)) {
      leader = player;
      tied = false;
    } else if (score == banked.at(*leader)) {
      tied = true;
    }
  }
  return Result{tied ? std::nullopt : leader};
}

// How a player's order executed, as far as the observed steps tell
struct Execution {
  StepId activated_at;
  std::optional<StepId> ended_at;
  std::optional<EndReason> end_reason;
};

// A successor is chosen for its predecessor when it was submitted at or after the predecessor activated and
// replaced no earlier selection
bool choseAfterActivation(bool replaced, StepId submitted_at, StepId predecessor_activated_at) {
  return !replaced && predecessor_activated_at <= submitted_at;
}

// An activating order hands over when its predecessor completed, the order was chosen for it, and it was sent
// at the first opportunity at or after the predecessor's completion: a choice made earlier would have been sent
// before and interrupted it
bool handsOver(const OrderTransmitted& successor, const std::optional<Execution>& predecessor) {
  return predecessor && predecessor->end_reason == EndReason::COMPLETED &&
         choseAfterActivation(successor.replaced.has_value(), successor.submitted_at, predecessor->activated_at) &&
         successor.transmitted_at ==
             transmission_schedule_policy::firstOpportunityAfterCompletion(*predecessor->ended_at);
}

// The player's chain while it is derived step by step, with what the derivation tracks beside it
struct Derivation {
  Chain chain;
  std::map<OrderNumber, int> held_bonuses;  // Handover bonus held per handing over order until it ends
  std::map<OrderNumber, Execution> executions;
  std::optional<OrderNumber> executed_last;  // The player's order that executed most recently
};

// An order activating over an executing one interrupts it, so it has no completed predecessor; otherwise its
// predecessor is the order that executed last
std::optional<Execution> predecessorOf(const Derivation& derivation, const OrderActivated& activated) {
  if (activated.replaced || !derivation.executed_last) {
    return std::nullopt;
  }
  return derivation.executions.at(*derivation.executed_last);
}

// A handover extends the chain; its bonus for its position in the chain is held until the order ends
Derivation countHandover(Derivation derivation, const OrderActivated& activated) {
  const int position = ++derivation.chain.length;
  const int bonus = scoring_policy::handoverBonus(position);
  derivation.held_bonuses[activated.order] = bonus;
  derivation.chain.handovers[activated.order] = HandoverGranted{activated.player, activated.order, position, bonus};
  return derivation;
}

// A broken chain starts over, and no completion is open for a successor to hand over from
Derivation breakChain(Derivation derivation) {
  derivation.chain.length = 0;
  derivation.chain.open_completion.reset();
  return derivation;
}

Derivation recordActivation(Derivation derivation, OrderNumber order, StepId at) {
  derivation.executions[order] = Execution{at, std::nullopt, std::nullopt};
  derivation.chain.last_activation = at;
  derivation.executed_last = order;
  derivation.chain.open_completion.reset();
  return derivation;
}

Derivation recordEnding(Derivation derivation, const OrderEnded& ended, StepId at) {
  auto execution = derivation.executions.find(ended.order);
  if (execution != derivation.executions.end()) {
    execution->second.ended_at = at;
    execution->second.end_reason = ended.reason;
  }
  return derivation;
}

// A handover's held bonus is banked by completion and dropped by any other ending
Derivation settleHandoverBonus(Derivation derivation, OrderNumber order, EndReason reason) {
  auto held = derivation.held_bonuses.find(order);
  if (held == derivation.held_bonuses.end()) {
    return derivation;
  }
  if (reason == EndReason::COMPLETED) {
    derivation.chain.bonus_banked += held->second;
  }
  derivation.held_bonuses.erase(held);
  return derivation;
}

// Taking over is where a handover is decided: the activating order hands over or breaks the chain
Derivation followActivation(Derivation derivation,
                            const OrderActivated& activated,
                            const OrderTransmitted& transmission,
                            StepId at) {
  const std::optional<Execution> predecessor = predecessorOf(derivation, activated);
  derivation = handsOver(transmission, predecessor) ? countHandover(std::move(derivation), activated)
                                                    : breakChain(std::move(derivation));
  return recordActivation(std::move(derivation), activated.order, at);
}

// An ending settles the order's handover bonus; completion opens a successor's handover, any other ending
// breaks the chain
Derivation followEnding(Derivation derivation, const OrderEnded& ended, StepId at) {
  derivation = recordEnding(std::move(derivation), ended, at);
  derivation = settleHandoverBonus(std::move(derivation), ended.order, ended.reason);
  if (ended.reason != EndReason::COMPLETED) {
    return breakChain(std::move(derivation));
  }
  derivation.chain.open_completion = at;
  return derivation;
}

// The chain follows the player's orders whose transmission is known: their activations, then their endings,
// then the player's elimination, which breaks the chain also when no order was executing
Derivation followStep(Derivation derivation,
                      const PlayerId& player,
                      const std::map<OrderNumber, OrderTransmitted>& transmissions,
                      const ObservedStep& step) {
  for (const OrderActivated& activated : mechanics::activationsOf(player, step.activations)) {
    auto transmission = transmissions.find(activated.order);
    if (transmission != transmissions.end()) {
      derivation = followActivation(std::move(derivation), activated, transmission->second, step.at);
    }
  }
  for (const OrderEnded& ended : mechanics::endingsOf(player, step.events)) {
    if (transmissions.count(ended.order) > 0) {
      derivation = followEnding(std::move(derivation), ended, step.at);
    }
  }
  if (step.alive.count(player) == 0) {
    derivation = breakChain(std::move(derivation));
  }
  return derivation;
}

// The player's chain as the known histories determine it, with the bonus it earned over the round
Chain deriveChain(const PlayerId& player,
                  const std::vector<OrderTransmitted>& transmitted,
                  const std::vector<ObservedStep>& steps) {
  const std::map<OrderNumber, OrderTransmitted> transmissions = mechanics::byOrder(transmitted);
  Derivation derivation;
  for (const ObservedStep& step : steps) {
    derivation = followStep(std::move(derivation), player, transmissions, step);
  }
  for (const auto& [order, bonus] : derivation.held_bonuses) {
    derivation.chain.bonus_held += bonus;
  }
  return derivation.chain;
}

// Handovers of the derived chain that the known chain did not count, or counted differently
std::vector<HandoverGranted> newlyGranted(const Chain& known, const Chain& derived) {
  std::vector<HandoverGranted> granted;
  for (const auto& [order, handover] : derived.handovers) {
    auto counted = known.handovers.find(order);
    if (counted == known.handovers.end() || !(counted->second == handover)) {
      granted.push_back(handover);
    }
  }
  return granted;
}

// Re-derive every player's chain from the known histories, bank the change of their bonus and report the
// handovers counted for the first time
std::tuple<PerPlayerScores, std::map<PlayerId, Chain>, std::vector<HandoverGranted>> bankHandovers(
    PerPlayerScores banked,
    std::map<PlayerId, Chain> chains,
    const mechanics::Transmissions& transmissions,
    const std::vector<ObservedStep>& steps) {
  std::vector<HandoverGranted> granted;
  for (auto& [player, score] : banked) {
    const Chain derived = deriveChain(player, mechanics::transmissionsOf(transmissions, player), steps);
    Chain& chain = chains[player];
    score += derived.bonus_banked - chain.bonus_banked;
    for (const HandoverGranted& handover : newlyGranted(chain, derived)) {
      granted.push_back(handover);
    }
    chain = derived;
  }
  return {std::move(banked), std::move(chains), std::move(granted)};
}

// Conclusion ends every chain and drops the handover bonus held for orders still executing
std::map<PlayerId, Chain> endChains(std::map<PlayerId, Chain> chains) {
  for (auto& [player, chain] : chains) {
    chain.length = 0;
    chain.bonus_held = 0;
  }
  return chains;
}

// An order's transmission counts once: a later record of a known order is not new
bool isNewTransmission(const std::vector<OrderTransmitted>& known, const OrderTransmitted& transmitted) {
  auto same_order = [&transmitted](const OrderTransmitted& other) { return other.order == transmitted.order; };
  return std::none_of(known.begin(), known.end(), same_order);
}

}  // namespace

State startRound(RoundId round, const std::vector<PlayerId>& players) {
  State state;
  state.round_ = round;
  for (const PlayerId& player : players) {
    state.scores_.banked[player] = 0;
  }
  return state;
}

std::tuple<State, std::vector<HandoverGranted>, std::optional<RoundConcluded>> observeStep(
    State state,
    StepId now,
    const std::vector<ActivationOutcome>& activations,
    const ArenaEvents& events,
    const std::set<PlayerId>& alive) {
  if (!isRunning(state)) {
    return {std::move(state), {}, std::nullopt};
  }

  state.now_ = now;
  state.scores_ = scoreEvents(std::move(state.scores_), events);
  state.steps_.push_back(ObservedStep{now, activations, events, alive});
  std::vector<HandoverGranted> granted;
  std::tie(state.scores_.banked, state.chains_, granted) =
      bankHandovers(std::move(state.scores_.banked), std::move(state.chains_), state.transmissions_, state.steps_);

  if (!roundIsOver(now, alive)) {
    return {std::move(state), std::move(granted), std::nullopt};
  }

  state.scores_ = settleAtConclusion(std::move(state.scores_));
  state.chains_ = endChains(std::move(state.chains_));
  state.result_ = decideResult(state.scores_.banked);
  return {state, std::move(granted), RoundConcluded{state.round_, *state.result_}};
}

std::tuple<State, std::vector<HandoverGranted>> observeTransmission(State state, const OrderTransmitted& transmitted) {
  if (!isRunning(state) || transmitted.round != state.round_ || state.scores_.banked.count(transmitted.player) == 0) {
    return {std::move(state), {}};
  }
  std::vector<OrderTransmitted>& known = state.transmissions_[transmitted.player];
  if (!isNewTransmission(known, transmitted)) {
    return {std::move(state), {}};
  }
  known.push_back(transmitted);
  std::vector<HandoverGranted> granted;
  std::tie(state.scores_.banked, state.chains_, granted) =
      bankHandovers(std::move(state.scores_.banked), std::move(state.chains_), state.transmissions_, state.steps_);
  return {std::move(state), std::move(granted)};
}

bool isRunning(const State& state) { return !state.result_.has_value(); }

View view(const State& state) {
  View result;
  for (const auto& [player, banked] : state.scores_.banked) {
    auto chain = state.chains_.find(player);
    const int length = chain == state.chains_.end() ? 0 : chain->second.length;
    result.players[player] = PlayerScore{banked, 0, length, scoring_policy::handoverBonus(length + 1)};
  }
  for (const auto& [player, player_held] : state.scores_.held) {
    for (const auto& [order, points] : player_held) {
      result.players[player].held += points;
    }
  }
  for (const auto& [player, chain] : state.chains_) {
    result.players[player].held += chain.bonus_held;
  }
  result.remaining_steps = std::max(0, pacing_policy::LAST_STEP.value - state.now_.value);
  result.result = state.result_;
  return result;
}

HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context) {
  auto chain = state.chains_.find(player);
  if (!isRunning(state) || chain == state.chains_.end()) {
    return HandoverProspect::NONE;
  }
  const std::optional<StepId> completion =
      context.expected_completion ? context.expected_completion : chain->second.open_completion;
  if (!completion) {
    return HandoverProspect::NONE;
  }
  // A choice made now hands over only if its submission is sent at the first opportunity after the completion
  const StepId handover_opportunity = transmission_schedule_policy::firstOpportunityAfterCompletion(*completion);
  const bool sent_in_time = transmission_schedule_policy::opportunityOfSubmission(context.now) == handover_opportunity;
  // The round concludes before an opportunity at or after its end could transmit the choice
  if (handover_opportunity >= pacing_policy::LAST_STEP || !sent_in_time || context.transmission_pending) {
    return HandoverProspect::NONE;
  }
  if (!context.selected_at) {
    return HandoverProspect::CHOOSE_NOW;
  }
  const std::optional<StepId>& activated = chain->second.last_activation;
  const bool qualifies =
      activated && choseAfterActivation(context.selection_replaced, *context.selected_at, *activated);
  return qualifies ? HandoverProspect::SUCCESSOR_READY : HandoverProspect::NONE;
}

}  // namespace round_authority
}  // namespace orbital
}  // namespace snake

#include "domain/orbital/round_authority.hpp"

#include <algorithm>
#include <set>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "round_authority_mechanics.hpp"
#include "snake/container_utils.hpp"

namespace snake {
namespace orbital {
namespace round_authority {

namespace {

// An ended order's held points are banked or dropped as the Scoring Policy decides for its end reason
Scores settleOrder(Scores scores, const PlayerId& player, OrderNumber order, EndReason reason) {
  std::optional<int> held;
  std::tie(scores.held, held) = containers::takeEntry(std::move(scores.held), player, order);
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
  for (const auto& [player, order] : containers::nestedKeysOf(scores.held)) {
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

using Transmissions = std::map<PlayerId, std::vector<OrderTransmitted>>;

// The facts a player's chain follows, one at a time
struct Activation {
  OrderTransmitted transmitted;  // The activating order's transmission
  bool interrupts;               // Whether the order replaced an executing one
  StepId at;
};
struct Ending {
  OrderNumber order;
  EndReason reason;
  StepId at;
};
struct Elimination {};
using ChainFact = std::variant<Activation, Ending, Elimination>;

// Activation of the player's last executed order, if any
std::optional<StepId> lastActivationOf(const ChainPhase& phase) {
  if (const auto* executing = std::get_if<Executing>(&phase)) {
    return executing->activated_at;
  }
  if (const auto* completed = std::get_if<Completed>(&phase)) {
    return completed->activated_at;
  }
  return std::get<NoPredecessor>(phase).last_activation;
}

// A successor is chosen for its predecessor when it was submitted at or after the predecessor activated and
// replaced no earlier selection
bool choseAfterActivation(bool replaced, StepId submitted_at, StepId predecessor_activated_at) {
  return !replaced && predecessor_activated_at <= submitted_at;
}

// An activating order hands over from a completed predecessor when it interrupted nothing, it was chosen for the
// predecessor, and it was sent at the first opportunity at or after the predecessor's completion: a choice made
// earlier would have been sent before and interrupted it
bool handsOver(const Activation& successor, const Completed& predecessor) {
  const OrderTransmitted& transmitted = successor.transmitted;
  return !successor.interrupts &&
         choseAfterActivation(transmitted.replaced.has_value(), transmitted.submitted_at, predecessor.activated_at) &&
         transmitted.transmitted_at ==
             transmission_schedule_policy::firstOpportunityAfterCompletion(predecessor.completed_at);
}

// A broken chain starts over: no order is left a successor could hand over from, and a bonus held for an executing
// order is dropped
Chain breakChain(Chain chain) {
  chain.length = 0;
  chain.phase = NoPredecessor{lastActivationOf(chain.phase)};
  return chain;
}

// A takeover without handover starts the chain over with the activated order
Chain startOver(Chain chain, const Activation& activation) {
  chain.length = 0;
  chain.phase = Executing{activation.transmitted.order, activation.at, 0};
  return chain;
}

// ----------------------------------------------------------------------------
// The chain's transitions: one row per phase and fact
// ----------------------------------------------------------------------------

// Without a completed predecessor, an activation hands over nothing
Chain follow(Chain chain, const NoPredecessor& /*phase*/, const Activation& activation) {
  return startOver(std::move(chain), activation);
}

// An activation over an executing order interrupts it: nothing is handed over, and the interrupted order's held bonus
// is dropped
Chain follow(Chain chain, const Executing& /*phase*/, const Activation& activation) {
  return startOver(std::move(chain), activation);
}

// Taking over is where a handover is decided: a handover extends the chain and holds the bonus for its position in
// the chain until the order ends; any other activation starts the chain over
Chain follow(Chain chain, const Completed& predecessor, const Activation& activation) {
  if (!handsOver(activation, predecessor)) {
    return startOver(std::move(chain), activation);
  }
  const OrderTransmitted& successor = activation.transmitted;
  const int position = ++chain.length;
  const int bonus = scoring_policy::handoverBonus(position);
  chain.handovers[successor.order] = HandoverGranted{successor.player, successor.order, position, bonus};
  chain.phase = Executing{successor.order, activation.at, bonus};
  return chain;
}

// The executing order's ending settles its held bonus: completion banks it and lets a successor hand over from the
// order; any other ending drops it and breaks the chain. Another order's ending is that of the order the executing
// one interrupted, which already started the chain over
Chain follow(Chain chain, const Executing& executing, const Ending& ending) {
  if (ending.order != executing.order) {
    return chain;
  }
  if (ending.reason != EndReason::COMPLETED) {
    return breakChain(std::move(chain));
  }
  chain.bonus_banked += executing.bonus_held;
  chain.phase = Completed{executing.activated_at, ending.at};
  return chain;
}

// Only an executing order ends: the Arena Authority reports no other ending, and such an ending changes nothing
Chain follow(Chain chain, const NoPredecessor& /*phase*/, const Ending& /*ending*/) { return chain; }
Chain follow(Chain chain, const Completed& /*phase*/, const Ending& /*ending*/) { return chain; }

// The player's elimination breaks the chain, also when no order executes
Chain follow(Chain chain, const NoPredecessor& /*phase*/, const Elimination& /*elimination*/) {
  return breakChain(std::move(chain));
}
Chain follow(Chain chain, const Executing& /*phase*/, const Elimination& /*elimination*/) {
  return breakChain(std::move(chain));
}
Chain follow(Chain chain, const Completed& /*phase*/, const Elimination& /*elimination*/) {
  return breakChain(std::move(chain));
}

// A fact moves the chain by the row for the chain's phase and the fact
Chain follow(Chain chain, const ChainFact& fact) {
  const ChainPhase phase = chain.phase;
  auto row_fn = [&chain](const auto& from, const auto& by) { return follow(std::move(chain), from, by); };
  return std::visit(row_fn, phase, fact);
}

// The chain follows the player's orders whose transmission is known. Within a step it follows their activations,
// then their endings, then the player's elimination
Chain followStep(Chain chain,
                 const PlayerId& player,
                 const std::map<OrderNumber, OrderTransmitted>& known,
                 const ObservedStep& step) {
  auto is_followed_fn = [&player, &known](const auto& fact) {
    return fact.player == player && known.count(fact.order) > 0;
  };
  for (const OrderActivated& activated :
       containers::filtered(containers::alternativesOf<OrderActivated>(step.activations), is_followed_fn)) {
    chain = follow(std::move(chain), Activation{known.at(activated.order), activated.replaced.has_value(), step.at});
  }
  for (const OrderEnded& ended :
       containers::filtered(containers::alternativesOf<OrderEnded>(step.events), is_followed_fn)) {
    chain = follow(std::move(chain), Ending{ended.order, ended.reason, step.at});
  }
  if (step.alive.count(player) == 0) {
    chain = follow(std::move(chain), Elimination{});
  }
  return chain;
}

// The player's chain as the known histories determine it, with the bonus it earned over the round: the steps in
// order, each followed from the chain the steps before left. The player's transmissions are indexed by order
// without loss, as an order's transmission is learned once (isNewTransmission)
Chain deriveChain(const PlayerId& player, const Transmissions& learned, const std::vector<ObservedStep>& steps) {
  const std::map<OrderNumber, OrderTransmitted> known =
      containers::indexedBy(containers::valueOr(learned, player, {}), &OrderTransmitted::order);
  auto follow_step_fn = [&player, &known](Chain chain, const ObservedStep& step) {
    return followStep(std::move(chain), player, known, step);
  };
  return containers::foldLeft(steps, Chain{}, follow_step_fn);
}

// Re-derive every player's chain from the known histories, bank the change of their bonus and report the
// handovers counted for the first time or counted differently; a withdrawn handover is not reported
std::tuple<PerPlayerScores, std::map<PlayerId, Chain>, std::vector<HandoverGranted>> bankHandovers(
    PerPlayerScores banked,
    std::map<PlayerId, Chain> chains,
    const Transmissions& transmissions,
    const std::vector<ObservedStep>& steps) {
  std::vector<HandoverGranted> granted;
  for (auto& [player, score] : banked) {
    const Chain derived = deriveChain(player, transmissions, steps);
    Chain& chain = chains[player];
    score += derived.bonus_banked - chain.bonus_banked;
    const std::vector<HandoverGranted> counted_now = containers::changedValues(chain.handovers, derived.handovers);
    granted.insert(granted.end(), counted_now.begin(), counted_now.end());
    chain = derived;
  }
  return {std::move(banked), std::move(chains), std::move(granted)};
}

// Conclusion ends every chain and drops the handover bonus held for orders still executing
std::map<PlayerId, Chain> endChains(std::map<PlayerId, Chain> chains) {
  for (auto& [player, chain] : chains) {
    chain = breakChain(std::move(chain));
  }
  return chains;
}

// Handover bonus held for the executing order, banked if it completes
int heldBonusOf(const ChainPhase& phase) {
  const auto* executing = std::get_if<Executing>(&phase);
  return executing ? executing->bonus_held : 0;
}

// Completion a successor could hand over from now, while no other order activated since and the snake lives
std::optional<StepId> openCompletionOf(const ChainPhase& phase) {
  const auto* completed = std::get_if<Completed>(&phase);
  return completed ? std::optional<StepId>{completed->completed_at} : std::nullopt;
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
    result.players[player].held += containers::sumOfValues(player_held);
  }
  for (const auto& [player, chain] : state.chains_) {
    result.players[player].held += heldBonusOf(chain.phase);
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
      context.expected_completion ? context.expected_completion : openCompletionOf(chain->second.phase);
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
  const std::optional<StepId> activated = lastActivationOf(chain->second.phase);
  const bool qualifies =
      activated && choseAfterActivation(context.selection_replaced, *context.selected_at, *activated);
  return qualifies ? HandoverProspect::SUCCESSOR_READY : HandoverProspect::NONE;
}

}  // namespace round_authority
}  // namespace orbital
}  // namespace snake

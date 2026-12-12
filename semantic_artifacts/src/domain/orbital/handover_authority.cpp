#include "domain/orbital/handover_authority.hpp"

#include <algorithm>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "handover_authority_mechanics.hpp"
#include "snake/container_utils.hpp"

namespace snake {
namespace orbital {
namespace handover_authority {

namespace {

using detail::Chain;
using detail::ChainState;
using detail::CompletedState;
using detail::ExecutingState;
using detail::NoPredecessorState;

using Transmissions = std::map<PlayerId, std::vector<OrderTransmitted>>;

// The events a player's chain processes, one at a time
struct ActivationEvent {
  OrderTransmitted transmitted;  // The activating order's transmission
  bool interrupts;               // Whether the order replaced an executing one
  StepId at;
};
struct EndingEvent {
  OrderNumber order;
  EndReason reason;
  StepId at;
};
struct EliminationEvent {};
using ChainEvent = std::variant<ActivationEvent, EndingEvent, EliminationEvent>;

// A successor is chosen for its predecessor when it was submitted at or after the predecessor activated and
// replaced no earlier selection
bool choseAfterActivation(bool replaced, StepId submitted_at, StepId predecessor_activated_at) {
  return !replaced && predecessor_activated_at <= submitted_at;
}

// An activating order hands over from a completed predecessor when it interrupted nothing, it was chosen for the
// predecessor, and it was sent at the first opportunity at or after the predecessor's completion: a choice made
// earlier would have been sent before and interrupted it
bool handsOver(const ActivationEvent& successor, const CompletedState& predecessor) {
  const OrderTransmitted& transmitted = successor.transmitted;
  return !successor.interrupts &&
         choseAfterActivation(transmitted.replaced.has_value(), transmitted.submitted_at, predecessor.activated_at) &&
         transmitted.transmitted_at ==
             transmission_schedule_policy::firstOpportunityAfterCompletion(predecessor.completed_at);
}

// The executing order ends: its held bonus is settled like the held points of the order, banked or dropped as the
// Scoring Policy decides for the reason it ends
Chain settleHeldBonus(Chain chain, EndReason reason) {
  switch (scoring_policy::settlementOf(reason)) {
    case scoring_policy::Settlement::BANK:
      chain.bonus_banked += mechanics::heldBonusOf(chain.state);
      break;
    case scoring_policy::Settlement::DROP:
      break;
  }
  return chain;
}

// A broken chain starts over: no order is left a successor could hand over from
Chain breakChain(Chain chain) {
  chain.length = 0;
  chain.state = NoPredecessorState{mechanics::lastActivationOf(chain.state)};
  return chain;
}

// A takeover without handover starts the chain over with the activated order
Chain startOver(Chain chain, const ActivationEvent& activation) {
  chain.length = 0;
  chain.state = ExecutingState{activation.transmitted.order, activation.at, 0};
  return chain;
}

// ----------------------------------------------------------------------------
// The chain's transitions: one per state and event
// ----------------------------------------------------------------------------

// Without a completed predecessor, an activation hands over nothing
Chain process(Chain chain, const NoPredecessorState& /*current_state*/, const ActivationEvent& activation) {
  return startOver(std::move(chain), activation);
}

// An activation over an executing order interrupts it: nothing is handed over, and the interrupted order's held bonus
// is settled as interrupted
Chain process(Chain chain, const ExecutingState& /*current_state*/, const ActivationEvent& activation) {
  return startOver(settleHeldBonus(std::move(chain), EndReason::INTERRUPTED), activation);
}

// Taking over is where a handover is decided: a handover extends the chain and holds the bonus for its position in
// the chain until the order ends; any other activation starts the chain over
Chain process(Chain chain, const CompletedState& predecessor, const ActivationEvent& activation) {
  if (!handsOver(activation, predecessor)) {
    return startOver(std::move(chain), activation);
  }
  const OrderTransmitted& successor = activation.transmitted;
  const int position = ++chain.length;
  const int bonus = scoring_policy::handoverBonus(position);
  chain.handovers[successor.order] = HandoverGranted{successor.player, successor.order, position, bonus};
  chain.state = ExecutingState{successor.order, activation.at, bonus};
  return chain;
}

// The executing order's ending settles its held bonus. Completion lets a successor hand over from the order; any
// other ending breaks the chain. Another order's ending is that of the order the executing one interrupted, which
// already started the chain over
Chain process(Chain chain, const ExecutingState& executing, const EndingEvent& ending) {
  if (ending.order != executing.order) {
    return chain;
  }
  chain = settleHeldBonus(std::move(chain), ending.reason);
  if (ending.reason != EndReason::COMPLETED) {
    return breakChain(std::move(chain));
  }
  chain.state = CompletedState{executing.activated_at, ending.at};
  return chain;
}

// Only an executing order ends: the Arena Authority reports no other ending, and such an ending changes nothing
Chain process(Chain chain, const NoPredecessorState& /*current_state*/, const EndingEvent& /*ending*/) { return chain; }
Chain process(Chain chain, const CompletedState& /*current_state*/, const EndingEvent& /*ending*/) { return chain; }

// The player's elimination breaks the chain, also when no order executes; an executing order ends eliminated
Chain process(Chain chain, const NoPredecessorState& /*current_state*/, const EliminationEvent& /*elimination*/) {
  return breakChain(std::move(chain));
}
Chain process(Chain chain, const ExecutingState& /*current_state*/, const EliminationEvent& /*elimination*/) {
  return breakChain(settleHeldBonus(std::move(chain), EndReason::ELIMINATED));
}
Chain process(Chain chain, const CompletedState& /*current_state*/, const EliminationEvent& /*elimination*/) {
  return breakChain(std::move(chain));
}

// An event moves the chain by the transition for the chain's state and the event
Chain process(Chain chain, const ChainEvent& event) {
  const ChainState state = chain.state;
  auto transition_fn = [&chain](const auto& from, const auto& by) { return process(std::move(chain), from, by); };
  return std::visit(transition_fn, state, event);
}

// The chain follows the player's orders whose transmission is known. Within a step it processes their activations,
// then their endings, then the player's elimination
Chain followStep(Chain chain,
                 const PlayerId& player,
                 const std::map<OrderNumber, OrderTransmitted>& known,
                 const ObservedStep& step) {
  auto is_followed_fn = [&player, &known](const auto& arena_event) {
    return arena_event.player == player && known.count(arena_event.order) > 0;
  };
  for (const OrderActivated& activated :
       containers::filtered(containers::alternativesOf<OrderActivated>(step.activations), is_followed_fn)) {
    chain =
        process(std::move(chain), ActivationEvent{known.at(activated.order), activated.replaced.has_value(), step.at});
  }
  for (const OrderEnded& ended :
       containers::filtered(containers::alternativesOf<OrderEnded>(step.events), is_followed_fn)) {
    chain = process(std::move(chain), EndingEvent{ended.order, ended.reason, step.at});
  }
  if (step.alive.count(player) == 0) {
    chain = process(std::move(chain), EliminationEvent{});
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

// Re-derive every player's chain from the known histories and report the change of their banked bonus and the
// handovers counted for the first time or counted differently; a withdrawn handover is not reported
std::tuple<std::map<PlayerId, Chain>, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> rederiveChains(
    std::map<PlayerId, Chain> chains, const Transmissions& transmissions, const std::vector<ObservedStep>& steps) {
  std::vector<HandoverGranted> granted;
  std::vector<scoring_policy::Bank> banked;
  for (auto& [player, chain] : chains) {
    const Chain derived = deriveChain(player, transmissions, steps);
    if (derived.bonus_banked != chain.bonus_banked) {
      banked.push_back(scoring_policy::Bank{player, derived.bonus_banked - chain.bonus_banked});
    }
    const std::vector<HandoverGranted> counted_now = containers::changedValues(chain.handovers, derived.handovers);
    granted.insert(granted.end(), counted_now.begin(), counted_now.end());
    chain = derived;
  }
  return {std::move(chains), std::move(granted), std::move(banked)};
}

// An order's transmission counts once: a later record of a known order is not new
bool isNewTransmission(const std::vector<OrderTransmitted>& known, const OrderTransmitted& transmitted) {
  auto same_order_fn = [&transmitted](const OrderTransmitted& other) { return other.order == transmitted.order; };
  return std::none_of(known.begin(), known.end(), same_order_fn);
}

}  // namespace

State startChains(const std::vector<PlayerId>& players) {
  State state;
  for (const PlayerId& player : players) {
    state.chains_[player] = Chain{};
  }
  return state;
}

std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeStep(
    State state, const ObservedStep& step) {
  if (state.ended_) {
    return {std::move(state), {}, {}};
  }
  state.steps_.push_back(step);
  std::vector<HandoverGranted> granted;
  std::vector<scoring_policy::Bank> banked;
  std::tie(state.chains_, granted, banked) =
      rederiveChains(std::move(state.chains_), state.transmissions_, state.steps_);
  return {std::move(state), std::move(granted), std::move(banked)};
}

std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeTransmission(
    State state, const OrderTransmitted& transmitted) {
  if (state.ended_ || state.chains_.count(transmitted.player) == 0) {
    return {std::move(state), {}, {}};
  }
  std::vector<OrderTransmitted>& known = state.transmissions_[transmitted.player];
  if (!isNewTransmission(known, transmitted)) {
    return {std::move(state), {}, {}};
  }
  known.push_back(transmitted);
  std::vector<HandoverGranted> granted;
  std::vector<scoring_policy::Bank> banked;
  std::tie(state.chains_, granted, banked) =
      rederiveChains(std::move(state.chains_), state.transmissions_, state.steps_);
  return {std::move(state), std::move(granted), std::move(banked)};
}

// Ending the chains breaks every chain and ends the orders still executing as the end of the round does
std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state) {
  std::vector<scoring_policy::Bank> banked;
  for (auto& [player, chain] : state.chains_) {
    const int banked_before = chain.bonus_banked;
    chain = breakChain(settleHeldBonus(std::move(chain), EndReason::ROUND_ENDED));
    if (chain.bonus_banked != banked_before) {
      banked.push_back(scoring_policy::Bank{player, chain.bonus_banked - banked_before});
    }
  }
  state.ended_ = true;
  return {std::move(state), std::move(banked)};
}

View view(const State& state) {
  View result;
  for (const auto& [player, chain] : state.chains_) {
    result.players[player] =
        PlayerChain{chain.length, mechanics::heldBonusOf(chain.state), scoring_policy::handoverBonus(chain.length + 1)};
  }
  return result;
}

HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context) {
  auto chain = state.chains_.find(player);
  if (state.ended_ || chain == state.chains_.end()) {
    return HandoverProspect::NONE;
  }
  const std::optional<StepId> completion =
      context.expected_completion ? context.expected_completion : mechanics::openCompletionOf(chain->second.state);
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
  const std::optional<StepId> activated = mechanics::lastActivationOf(chain->second.state);
  const bool qualifies =
      activated && choseAfterActivation(context.selection_replaced, *context.selected_at, *activated);
  return qualifies ? HandoverProspect::SUCCESSOR_READY : HandoverProspect::NONE;
}

}  // namespace handover_authority
}  // namespace orbital
}  // namespace snake

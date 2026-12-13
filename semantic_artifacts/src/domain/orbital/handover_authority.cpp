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
#include "snake/state_machine.hpp"

namespace snake {
namespace orbital {
namespace handover_authority {

namespace {

using detail::Chain;
using detail::ChainData;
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
struct RoundEndEvent {};
using ChainEvent = std::variant<ActivationEvent, EndingEvent, EliminationEvent, RoundEndEvent>;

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
ChainData settleHeldBonus(ChainData data, int bonus_held, EndReason reason) {
  switch (scoring_policy::settlementOf(reason)) {
    case scoring_policy::Settlement::BANK:
      data.bonus_banked += bonus_held;
      break;
    case scoring_policy::Settlement::DROP:
      break;
  }
  return data;
}

// ----------------------------------------------------------------------------
// The chain's transitions: one per state and event. A chain that breaks or starts over returns to length zero
// ----------------------------------------------------------------------------

// What a transition of the chain returns: the chain's data and one of the states the transition may move to
template <typename... TStates>
using ChainDataAndOneOf = fsm::DataAndOneOf<ChainData, TStates...>;

// Without a completed predecessor, an activation hands over nothing: the chain starts over with the activated order
ChainDataAndOneOf<ExecutingState> startWithoutPredecessorTransition(ChainData data,
                                                                    const NoPredecessorState& /*current_state*/,
                                                                    const ActivationEvent& activation_event) {
  data.length = 0;
  return {std::move(data), ExecutingState{activation_event.transmitted.order, activation_event.at, 0}};
}

// Only an executing order ends: the Arena Authority reports no other ending, and such an ending changes nothing
template <typename TState>
ChainDataAndOneOf<TState> ignoreEndingTransition(ChainData data,
                                                 const TState& current_state,
                                                 const EndingEvent& /*ending_event*/) {
  return {std::move(data), current_state};
}

// The player's elimination breaks the chain, also when no order executes
ChainDataAndOneOf<NoPredecessorState> eliminateWithoutPredecessorTransition(
    ChainData data, const NoPredecessorState& current_state, const EliminationEvent& /*elimination_event*/) {
  data.length = 0;
  return {std::move(data), current_state};
}

// The end of the round breaks the chain in every state
ChainDataAndOneOf<NoPredecessorState> endRoundWithoutPredecessorTransition(ChainData data,
                                                                           const NoPredecessorState& current_state,
                                                                           const RoundEndEvent& /*round_end_event*/) {
  data.length = 0;
  return {std::move(data), current_state};
}

// An activation over an executing order interrupts it: nothing is handed over, the interrupted order's held bonus is
// settled as interrupted, and the chain starts over with the activated order
ChainDataAndOneOf<ExecutingState> interruptTransition(ChainData data,
                                                      const ExecutingState& current_state,
                                                      const ActivationEvent& activation_event) {
  data = settleHeldBonus(std::move(data), current_state.bonus_held, EndReason::INTERRUPTED);
  data.length = 0;
  return {std::move(data), ExecutingState{activation_event.transmitted.order, activation_event.at, 0}};
}

// The executing order's ending settles its held bonus. Completion lets a successor hand over from the order; any
// other ending breaks the chain. Another order's ending is that of the order the executing one interrupted, which
// already started the chain over
ChainDataAndOneOf<CompletedState, NoPredecessorState, ExecutingState> endExecutionTransition(
    ChainData data, const ExecutingState& current_state, const EndingEvent& ending_event) {
  if (ending_event.order != current_state.order) {
    return {std::move(data), current_state};
  }
  data = settleHeldBonus(std::move(data), current_state.bonus_held, ending_event.reason);
  if (ending_event.reason != EndReason::COMPLETED) {
    data.length = 0;
    return {std::move(data), NoPredecessorState{current_state.activated_at}};
  }
  return {std::move(data), CompletedState{current_state.activated_at, ending_event.at}};
}

// An executing order ends eliminated
ChainDataAndOneOf<NoPredecessorState> eliminateExecutingTransition(ChainData data,
                                                                   const ExecutingState& current_state,
                                                                   const EliminationEvent& /*elimination_event*/) {
  data = settleHeldBonus(std::move(data), current_state.bonus_held, EndReason::ELIMINATED);
  data.length = 0;
  return {std::move(data), NoPredecessorState{current_state.activated_at}};
}

// An executing order ends as the round ends
ChainDataAndOneOf<NoPredecessorState> endRoundExecutingTransition(ChainData data,
                                                                  const ExecutingState& current_state,
                                                                  const RoundEndEvent& /*round_end_event*/) {
  data = settleHeldBonus(std::move(data), current_state.bonus_held, EndReason::ROUND_ENDED);
  data.length = 0;
  return {std::move(data), NoPredecessorState{current_state.activated_at}};
}

// Taking over is where a handover is decided: a handover extends the chain and holds the bonus for its position in
// the chain until the order ends; any other activation starts the chain over with the activated order
ChainDataAndOneOf<ExecutingState> takeOverTransition(ChainData data,
                                                     const CompletedState& predecessor_state,
                                                     const ActivationEvent& activation_event) {
  const OrderTransmitted& successor = activation_event.transmitted;
  if (!handsOver(activation_event, predecessor_state)) {
    data.length = 0;
    return {std::move(data), ExecutingState{successor.order, activation_event.at, 0}};
  }
  const int position = ++data.length;
  const int bonus = scoring_policy::handoverBonus(position);
  data.handovers[successor.order] = HandoverGranted{successor.player, successor.order, position, bonus};
  return {std::move(data), ExecutingState{successor.order, activation_event.at, bonus}};
}

ChainDataAndOneOf<NoPredecessorState> eliminateAfterCompletionTransition(
    ChainData data, const CompletedState& current_state, const EliminationEvent& /*elimination_event*/) {
  data.length = 0;
  return {std::move(data), NoPredecessorState{current_state.activated_at}};
}

ChainDataAndOneOf<NoPredecessorState> endRoundAfterCompletionTransition(ChainData data,
                                                                        const CompletedState& current_state,
                                                                        const RoundEndEvent& /*round_end_event*/) {
  data.length = 0;
  return {std::move(data), NoPredecessorState{current_state.activated_at}};
}

// The chain's state machine: its data, its states, the events it processes and the transition for each state and
// event
using ChainStateMachine =
    fsm::StateMachine<ChainData,
                      ChainState,
                      ChainEvent,
                      fsm::Transition<NoPredecessorState, ActivationEvent, startWithoutPredecessorTransition>,
                      fsm::Transition<NoPredecessorState, EndingEvent, ignoreEndingTransition<NoPredecessorState>>,
                      fsm::Transition<NoPredecessorState, EliminationEvent, eliminateWithoutPredecessorTransition>,
                      fsm::Transition<NoPredecessorState, RoundEndEvent, endRoundWithoutPredecessorTransition>,
                      fsm::Transition<ExecutingState, ActivationEvent, interruptTransition>,
                      fsm::Transition<ExecutingState, EndingEvent, endExecutionTransition>,
                      fsm::Transition<ExecutingState, EliminationEvent, eliminateExecutingTransition>,
                      fsm::Transition<ExecutingState, RoundEndEvent, endRoundExecutingTransition>,
                      fsm::Transition<CompletedState, ActivationEvent, takeOverTransition>,
                      fsm::Transition<CompletedState, EndingEvent, ignoreEndingTransition<CompletedState>>,
                      fsm::Transition<CompletedState, EliminationEvent, eliminateAfterCompletionTransition>,
                      fsm::Transition<CompletedState, RoundEndEvent, endRoundAfterCompletionTransition>>;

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
    chain = ChainStateMachine::process(
        std::move(chain), ActivationEvent{known.at(activated.order), activated.replaced.has_value(), step.at});
  }
  for (const OrderEnded& ended :
       containers::filtered(containers::alternativesOf<OrderEnded>(step.events), is_followed_fn)) {
    chain = ChainStateMachine::process(std::move(chain), EndingEvent{ended.order, ended.reason, step.at});
  }
  if (step.alive.count(player) == 0) {
    chain = ChainStateMachine::process(std::move(chain), EliminationEvent{});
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
    if (derived.data.bonus_banked != chain.data.bonus_banked) {
      banked.push_back(scoring_policy::Bank{player, derived.data.bonus_banked - chain.data.bonus_banked});
    }
    const std::vector<HandoverGranted> counted_now =
        containers::changedValues(chain.data.handovers, derived.data.handovers);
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

// Ending the chains lets every chain process the end of the round
std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state) {
  std::vector<scoring_policy::Bank> banked;
  for (auto& [player, chain] : state.chains_) {
    const int banked_before = chain.data.bonus_banked;
    chain = ChainStateMachine::process(std::move(chain), RoundEndEvent{});
    if (chain.data.bonus_banked != banked_before) {
      banked.push_back(scoring_policy::Bank{player, chain.data.bonus_banked - banked_before});
    }
  }
  state.ended_ = true;
  return {std::move(state), std::move(banked)};
}

View view(const State& state) {
  View result;
  for (const auto& [player, chain] : state.chains_) {
    result.players[player] = PlayerChain{
        chain.data.length, mechanics::heldBonusOf(chain.state), scoring_policy::handoverBonus(chain.data.length + 1)};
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

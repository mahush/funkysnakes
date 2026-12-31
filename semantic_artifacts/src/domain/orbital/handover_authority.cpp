#include "domain/orbital/handover_authority.hpp"

#include <algorithm>
#include <tuple>
#include <utility>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "snake/container_utils.hpp"

namespace snake {
namespace orbital {
namespace handover_authority {

namespace {

using Transmissions = std::map<PlayerId, std::vector<OrderTransmitted>>;

// How a player's order executed, as far as the observed steps tell
struct Execution {
  OrderNumber order;
  StepId activated_at;
  std::optional<StepId> ended_at;
  std::optional<EndReason> end_reason;
};

bool chosenForPredecessor(bool replaced_a_selection, StepId submitted_at, StepId predecessor_activated_at) {
  const bool submitted_since_activation = submitted_at >= predecessor_activated_at;
  return submitted_since_activation && !replaced_a_selection;
}

bool handsOver(const OrderTransmitted& successor, const std::optional<Execution>& predecessor) {
  const bool predecessor_completed = predecessor && predecessor->end_reason == EndReason::COMPLETED;
  if (!predecessor_completed) {
    return false;
  }
  const bool sent_at_first_opportunity_after_completion =
      successor.transmitted_at == transmission_schedule_policy::firstOpportunityAfterCompletion(*predecessor->ended_at);
  return sent_at_first_opportunity_after_completion &&
         chosenForPredecessor(successor.replaced.has_value(), successor.submitted_at, predecessor->activated_at);
}

// The player's chain while it is derived step by step, with what the derivation tracks beside it
struct Derivation {
  Chain chain;
  std::map<OrderNumber, int> held_bonus_by_order;  // Handover bonus held per handing over order until it ends
  // The player's order that executed most recently, the only one a successor can hand over from
  std::optional<Execution> last_execution;
};

// An order activating over an executing one interrupts it, so it has no completed predecessor; otherwise its
// predecessor is the order that executed last
std::optional<Execution> predecessorOf(const Derivation& derivation, const OrderActivated& activated) {
  if (activated.interrupted) {
    return std::nullopt;
  }
  return derivation.last_execution;
}

// A held handover bonus is settled like the held points of its order: the Scoring Policy decides for the order's end
// reason whether it is banked
int bankedOnEnding(int bonus_held, EndReason reason) {
  switch (scoring_policy::settlementOf(reason)) {
    case scoring_policy::Settlement::BANK:
      return bonus_held;
    case scoring_policy::Settlement::DROP:
      return 0;
  }
  return 0;
}

// A broken chain starts over, and no completion is open for a successor to hand over from
Derivation breakChain(Derivation derivation) {
  derivation.chain.length = 0;
  derivation.chain.completion_open_to_successor.reset();
  return derivation;
}

// Taking over is where a handover is decided. A handover extends the chain, and the bonus for its position in
// the chain is held until the order ends; any other activation breaks the chain. Either way the activated order
// executes from now on, which closes the completion a successor could have handed over from
Derivation followActivation(Derivation derivation,
                            const OrderActivated& activated,
                            const OrderTransmitted& transmission,
                            StepId at) {
  if (handsOver(transmission, predecessorOf(derivation, activated))) {
    const int position = ++derivation.chain.length;
    const int bonus = scoring_policy::handoverBonus(position);
    derivation.held_bonus_by_order[activated.order] = bonus;
    derivation.chain.handovers_by_successor[activated.order] =
        HandoverGranted{activated.player, activated.order, position, bonus};
  } else {
    derivation = breakChain(std::move(derivation));
  }
  derivation.last_execution = Execution{activated.order, at, std::nullopt, std::nullopt};
  derivation.chain.last_activated_at = at;
  derivation.chain.completion_open_to_successor.reset();
  return derivation;
}

// An ending ends its order's execution and settles the order's handover bonus. Completion lets a successor
// hand over; any other ending breaks the chain
Derivation followEnding(Derivation derivation, const OrderEnded& ended, StepId at) {
  if (derivation.last_execution && derivation.last_execution->order == ended.order) {
    derivation.last_execution->ended_at = at;
    derivation.last_execution->end_reason = ended.reason;
  }
  std::optional<int> bonus;
  std::tie(derivation.held_bonus_by_order, bonus) =
      containers::takeEntry(std::move(derivation.held_bonus_by_order), ended.order);
  derivation.chain.bonus_banked += bankedOnEnding(bonus.value_or(0), ended.reason);
  if (ended.reason != EndReason::COMPLETED) {
    return breakChain(std::move(derivation));
  }
  derivation.chain.completion_open_to_successor = at;
  return derivation;
}

// The chain follows the player's orders whose transmission is known. Within a step it follows their activations,
// then their endings, then the player's elimination, which breaks the chain also when no order was executing
Derivation followStep(Derivation derivation,
                      const PlayerId& player,
                      const std::map<OrderNumber, OrderTransmitted>& known,
                      const ObservedStep& step) {
  const auto is_followed_fn = [&player, &known](const auto& fact) {
    return fact.player == player && known.count(fact.order) > 0;
  };
  for (const OrderActivated& activated :
       containers::filtered(containers::alternativesOf<OrderActivated>(step.activations), is_followed_fn)) {
    derivation = followActivation(std::move(derivation), activated, known.at(activated.order), step.at);
  }
  for (const OrderEnded& ended :
       containers::filtered(containers::alternativesOf<OrderEnded>(step.events), is_followed_fn)) {
    derivation = followEnding(std::move(derivation), ended, step.at);
  }
  if (step.alive.count(player) == 0) {
    derivation = breakChain(std::move(derivation));
  }
  return derivation;
}

// The player's chain as the known histories determine it, with the bonus it earned over the round: the steps in
// order, each followed from the chain the steps before left. The player's transmissions are indexed by order
// without loss, as an order's transmission is learned once (isNewTransmission)
Chain deriveChain(const PlayerId& player, const Transmissions& learned, const std::vector<ObservedStep>& steps) {
  const std::map<OrderNumber, OrderTransmitted> known =
      containers::indexedBy(containers::valueOr(learned, player, {}), &OrderTransmitted::order);
  const auto follow_step_fn = [&player, &known](Derivation derivation, const ObservedStep& step) {
    return followStep(std::move(derivation), player, known, step);
  };
  Derivation derivation = containers::foldLeft(steps, Derivation{}, follow_step_fn);
  derivation.chain.bonus_held = containers::sumOfValues(derivation.held_bonus_by_order);
  return derivation.chain;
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
    const std::vector<HandoverGranted> counted_now =
        containers::changedValues(chain.handovers_by_successor, derived.handovers_by_successor);
    granted.insert(granted.end(), counted_now.begin(), counted_now.end());
    chain = derived;
  }
  return {std::move(chains), std::move(granted), std::move(banked)};
}

// An order's transmission counts once: a later record of a known order is not new
bool isNewTransmission(const std::vector<OrderTransmitted>& known, const OrderTransmitted& transmitted) {
  const auto same_order_fn = [&transmitted](const OrderTransmitted& other) { return other.order == transmitted.order; };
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
    return {std::move(state), std::vector<HandoverGranted>{}, std::vector<scoring_policy::Bank>{}};
  }
  state.observed_steps_.push_back(step);
  std::vector<HandoverGranted> granted;
  std::vector<scoring_policy::Bank> banked;
  std::tie(state.chains_, granted, banked) =
      rederiveChains(std::move(state.chains_), state.learned_transmissions_, state.observed_steps_);
  return {std::move(state), std::move(granted), std::move(banked)};
}

std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeTransmission(
    State state, const OrderTransmitted& transmitted) {
  if (state.ended_ || state.chains_.count(transmitted.player) == 0) {
    return {std::move(state), std::vector<HandoverGranted>{}, std::vector<scoring_policy::Bank>{}};
  }
  std::vector<OrderTransmitted>& known = state.learned_transmissions_[transmitted.player];
  if (!isNewTransmission(known, transmitted)) {
    return {std::move(state), std::vector<HandoverGranted>{}, std::vector<scoring_policy::Bank>{}};
  }
  known.push_back(transmitted);
  std::vector<HandoverGranted> granted;
  std::vector<scoring_policy::Bank> banked;
  std::tie(state.chains_, granted, banked) =
      rederiveChains(std::move(state.chains_), state.learned_transmissions_, state.observed_steps_);
  return {std::move(state), std::move(granted), std::move(banked)};
}

// Ending the chains breaks every chain and ends the orders still executing as the end of the round does
std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state) {
  std::vector<scoring_policy::Bank> banked;
  for (auto& [player, chain] : state.chains_) {
    const int bonus = bankedOnEnding(chain.bonus_held, EndReason::ROUND_ENDED);
    if (bonus != 0) {
      banked.push_back(scoring_policy::Bank{player, bonus});
    }
    chain.bonus_banked += bonus;
    chain.length = 0;
    chain.bonus_held = 0;
  }
  state.ended_ = true;
  return {std::move(state), std::move(banked)};
}

View view(const State& state) {
  View result;
  for (const auto& [player, chain] : state.chains_) {
    result.players[player] =
        PlayerChain{chain.length, chain.bonus_held, scoring_policy::handoverBonus(chain.length + 1)};
  }
  return result;
}

HandoverOutlook handoverOutlook(const State& state, const PlayerId& player, const OutlookContext& context) {
  const auto chain = state.chains_.find(player);
  if (state.ended_ || chain == state.chains_.end()) {
    return HandoverOutlook::NONE;
  }
  const std::optional<StepId> completion =
      context.expected_completion ? context.expected_completion : chain->second.completion_open_to_successor;
  if (!completion) {
    return HandoverOutlook::NONE;
  }
  const StepId handover_opportunity = transmission_schedule_policy::firstOpportunityAfterCompletion(*completion);
  const bool submission_meets_handover_opportunity =
      transmission_schedule_policy::opportunityOfSubmission(context.now) == handover_opportunity;
  const bool round_concludes_before_transmission = handover_opportunity >= pacing_policy::LAST_STEP;
  if (!submission_meets_handover_opportunity || round_concludes_before_transmission ||
      context.transmitted_order_waiting) {
    return HandoverOutlook::NONE;
  }
  if (!context.selection_submitted_at) {
    return HandoverOutlook::CHOOSE_NOW;
  }
  const std::optional<StepId>& activated = chain->second.last_activated_at;
  const bool selection_hands_over =
      activated &&
      chosenForPredecessor(context.selection_replaced_another, *context.selection_submitted_at, *activated);
  return selection_hands_over ? HandoverOutlook::SUCCESSOR_READY : HandoverOutlook::NONE;
}

}  // namespace handover_authority
}  // namespace orbital
}  // namespace snake

#include "domain/orbital/round_authority.hpp"

#include <algorithm>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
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

}  // namespace

State startRound(RoundId round, const std::vector<PlayerId>& players) {
  State state;
  state.round_ = round;
  for (const PlayerId& player : players) {
    state.scores_.banked[player] = 0;
  }
  state.chains_ = handover_authority::startChains(players);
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
  std::vector<HandoverGranted> granted;
  std::vector<scoring_policy::Bank> bonus;
  std::tie(state.chains_, granted, bonus) = handover_authority::observeStep(
      std::move(state.chains_), handover_authority::ObservedStep{now, activations, events, alive});
  state.scores_ = mechanics::applyEffects(std::move(state.scores_), bonus);

  if (!roundIsOver(now, alive)) {
    return {std::move(state), std::move(granted), std::nullopt};
  }

  state.scores_ = settleAtConclusion(std::move(state.scores_));
  std::vector<scoring_policy::Bank> bonus_at_end;
  std::tie(state.chains_, bonus_at_end) = handover_authority::endChains(std::move(state.chains_));
  state.scores_ = mechanics::applyEffects(std::move(state.scores_), bonus_at_end);
  state.result_ = decideResult(state.scores_.banked);
  return {state, std::move(granted), RoundConcluded{state.round_, *state.result_}};
}

std::tuple<State, std::vector<HandoverGranted>> observeTransmission(State state, const OrderTransmitted& transmitted) {
  if (transmitted.round != state.round_) {
    return {std::move(state), {}};
  }
  std::vector<HandoverGranted> granted;
  std::vector<scoring_policy::Bank> bonus;
  std::tie(state.chains_, granted, bonus) =
      handover_authority::observeTransmission(std::move(state.chains_), transmitted);
  state.scores_ = mechanics::applyEffects(std::move(state.scores_), bonus);
  return {std::move(state), std::move(granted)};
}

bool isRunning(const State& state) { return !state.result_.has_value(); }

View view(const State& state) {
  View result;
  const handover_authority::View chains = handover_authority::view(state.chains_);
  for (const auto& [player, banked] : state.scores_.banked) {
    const handover_authority::PlayerChain chain = containers::valueOr(chains.players, player, {});
    result.players[player] = PlayerScore{banked, chain.bonus_held, chain.length, chain.next_bonus};
  }
  for (const auto& [player, player_held] : state.scores_.held) {
    result.players[player].held += containers::sumOfValues(player_held);
  }
  result.remaining_steps = std::max(0, pacing_policy::LAST_STEP.value - state.now_.value);
  result.result = state.result_;
  return result;
}

HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context) {
  return handover_authority::handoverProspect(state.chains_, player, context);
}

}  // namespace round_authority
}  // namespace orbital
}  // namespace snake

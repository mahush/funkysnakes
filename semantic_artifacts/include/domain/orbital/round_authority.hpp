#pragma once

#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

#include "domain/common/game_types.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/arena_events.hpp"
#include "domain/orbital/handover_authority.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/scoring_policy.hpp"

namespace snake {
namespace orbital {
namespace round_authority {

/**
 * Orbital Round Authority - owns whether the round runs, the players' banked and held points and the result
 *
 * It does not decide point values (Scoring Policy), the time limit (Pacing Policy) or handovers (Handover Authority).
 *
 * @esa role Domain Authority
 */

struct Result {
  std::optional<PlayerId> winner;

  bool operator==(const Result& other) const noexcept { return winner == other.winner; }
};

/**
 * No step follows the one that concluded the round.
 */
struct RoundConcluded {
  RoundId round{};
  Result result;
};

using handover_authority::HandoverGranted;

struct Scores {
  PerPlayerScores banked;
  std::map<PlayerId, std::map<OrderNumber, int>> held;
};

struct View;
using handover_authority::HandoverOutlook;
using handover_authority::OutlookContext;

class State {
 private:
  RoundId round_{};
  StepId now_{0};
  Scores scores_;
  std::optional<Result> result_;
  handover_authority::State chains_;

  friend State startRound(RoundId round, const std::vector<PlayerId>& players);

  friend std::tuple<State, std::vector<HandoverGranted>, std::optional<RoundConcluded>> observeStep(
      State state,
      StepId now,
      const std::vector<ActivationOutcome>& activations,
      const ArenaEvents& events,
      const std::set<PlayerId>& alive);
  friend std::tuple<State, std::vector<HandoverGranted>> observeTransmission(State state,
                                                                             const OrderTransmitted& transmitted);

  friend bool isRunning(const State& state);
  friend View view(const State& state);
  friend HandoverOutlook handoverOutlook(const State& state, const PlayerId& player, const OutlookContext& context);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

State startRound(RoundId round, const std::vector<PlayerId>& players);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * Admitted input: every step of this round exactly once, in step order, with its events in the order the Arena
 * Authority reported them.
 */
std::tuple<State, std::vector<HandoverGranted>, std::optional<RoundConcluded>> observeStep(
    State state,
    StepId now,
    const std::vector<ActivationOutcome>& activations,
    const ArenaEvents& events,
    const std::set<PlayerId>& alive);

/**
 * Admitted input: transmissions in any order relative to the steps.
 */
std::tuple<State, std::vector<HandoverGranted>> observeTransmission(State state, const OrderTransmitted& transmitted);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

bool isRunning(const State& state);

struct PlayerScore {
  int banked;
  int held;
  int chain_length;
  int next_handover_bonus;
};

struct View {
  std::map<PlayerId, PlayerScore> players;
  int steps_to_time_limit{};
  std::optional<Result> result;
};

View view(const State& state);

HandoverOutlook handoverOutlook(const State& state, const PlayerId& player, const OutlookContext& context);

}  // namespace round_authority
}  // namespace orbital
}  // namespace snake

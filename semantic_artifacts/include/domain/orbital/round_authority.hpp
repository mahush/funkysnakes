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
 * Orbital Round Authority - owns the evolution of an Orbital Orders round as a whole
 *
 * Owns whether the round runs, the banked and held points and the final result. It sits beside the Arena and
 * Order Selection Authorities: it reads what the Arena Authority reports and the Order Selection Authority's
 * transmission history, uses the Orbital Scoring Policy for point values and the Orbital Pacing Policy for the round
 * duration, and announces the conclusion as an intent, which the realization routes to the Arena Authority (end of
 * execution) and to the Order Selection Authority (cancel the selections).
 *
 * It nests the Orbital Handover Authority, which owns the players' handover chains: the Round Authority passes it
 * every step while the round runs and every transmission of the round, banks the handover bonus it reports and
 * shows the bonus it holds as held points; conclusion ends the chains.
 *
 * Points: an event's points are applied as the Scoring Policy's point effects say; points held for
 * an order are settled when the order ends, as the Scoring Policy decides for its end reason. An
 * order ends when the Arena Authority reports its ending, or with the round when it concludes while it
 * still executes.
 *
 * Within one step, the step's events are scored before conclusion is checked, so a step due at
 * the end of the round still counts.
 *
 * Scores shown before the transmission history is complete are provisional (Handover Authority).
 *
 * @esa role Domain Authority
 */

/**
 * @brief Outcome of a concluded round
 */
struct Result {
  std::optional<PlayerId> winner;  // Highest banked score; empty for a draw

  bool operator==(const Result& other) const noexcept { return winner == other.winner; }
};

/**
 * @brief Intent announcing that the round concluded
 *
 * Conclusion ends the round's time: no step follows the one that concluded the round.
 */
struct RoundConcluded {
  RoundId round;
  Result result;
};

using HandoverGranted = handover_authority::HandoverGranted;

/**
 * @brief Banked points per player and points held per executing order
 */
struct Scores {
  PerPlayerScores banked;
  std::map<PlayerId, std::map<OrderNumber, int>> held;  // Points held per player and executing order
};

struct View;
using HandoverProspect = handover_authority::HandoverProspect;
using ProspectContext = handover_authority::ProspectContext;

/**
 * @brief Round state owned by the Orbital Round Authority
 *
 * A value that callers store, pass and replace with the results of the transitions below. Its
 * fields are private: the round is read through the queries and evolves only through the
 * transitions.
 */
class State {
 private:
  RoundId round_;
  StepId now_{0};                     // Last observed step
  Scores scores_;                     // Banked points per player, held points per order
  std::optional<Result> result_;      // Set once the round concluded
  handover_authority::State chains_;  // The players' handover chains

  // Construction
  friend State startRound(RoundId round, const std::vector<PlayerId>& players);

  // Transitions
  friend std::tuple<State, std::vector<HandoverGranted>, std::optional<RoundConcluded>> observeStep(
      State state,
      StepId now,
      const std::vector<ActivationOutcome>& activations,
      const ArenaEvents& events,
      const std::set<PlayerId>& alive);
  friend std::tuple<State, std::vector<HandoverGranted>> observeTransmission(State state,
                                                                             const OrderTransmitted& transmitted);

  // Queries
  friend bool isRunning(const State& state);
  friend View view(const State& state);
  friend HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

/**
 * @brief Start a round
 *
 * @param round Identity of the round
 * @param players Players taking part, all starting with zero points
 * @return Running round
 */
State startRound(RoundId round, const std::vector<PlayerId>& players);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * @brief Score one arena step and conclude the round if it is over
 *
 * The round is over with the Pacing Policy's last step or when no snake is alive any more.
 * Steps observed after conclusion change nothing.
 *
 * The step is passed to the Handover Authority; the handover bonus it banks with the step is added to the banked
 * points.
 *
 * Admitted input: every step of this round exactly once, in step order, with its events in the
 * order the Arena Authority reported them. A step observed twice is scored twice, and steps out of order
 * can attribute food to an order that already ended; delivering complete steps once and in order
 * is the realization's guarantee.
 *
 * @param state Current round state
 * @param now The observed step
 * @param activations Activation outcomes of the step
 * @param events Arena events of the step, in order
 * @param alive Players whose snake is still alive after the step
 * @return Tuple of (updated state, handovers counted with this step, conclusion intent if the round
 *         concluded with this step)
 */
std::tuple<State, std::vector<HandoverGranted>, std::optional<RoundConcluded>> observeStep(
    State state,
    StepId now,
    const std::vector<ActivationOutcome>& activations,
    const ArenaEvents& events,
    const std::set<PlayerId>& alive);

/**
 * @brief Learn that a player's order was transmitted
 *
 * A transmission of this round is passed to the Handover Authority, which counts the handovers it reveals; the
 * change of the handover bonus it banks is added to the banked points. A transmission of another round changes
 * nothing; after conclusion the ended chains count nothing more.
 *
 * Admitted input: the Order Selection Authority's transmissions of this round, in any order relative to the
 * steps.
 *
 * @param state Current round state
 * @param transmitted The transmission
 * @return Tuple of (updated round state, handovers counted now)
 */
std::tuple<State, std::vector<HandoverGranted>> observeTransmission(State state, const OrderTransmitted& transmitted);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

/**
 * @brief Whether the round is still running (not yet concluded)
 *
 * @param state Current round state
 * @return True until the round concluded
 */
bool isRunning(const State& state);

/**
 * @brief A player's points
 */
struct PlayerScore {
  int banked;
  int held;           // Points of the executing order that count only if it completes
  int chain;          // Consecutive handovers of the current chain
  int next_handover;  // Bonus the next handover of the chain would earn
};

/**
 * @brief Projection of the round state for presentation
 */
struct View {
  std::map<PlayerId, PlayerScore> players;
  int remaining_steps;  // Steps still to come up to the last step of the round
  std::optional<Result> result;
};

/**
 * @brief Project the round state
 *
 * @param state Current round state
 * @return Points per player, remaining steps and the result once concluded
 */
View view(const State& state);

/**
 * @brief What choosing a successor would earn a player now
 *
 * As the Handover Authority decides; conclusion has ended the chains.
 *
 * @param state Current round state
 * @param player The player
 * @param context The player's orders and current step as the other owners know them
 * @return The Handover Authority's prospect; NONE after conclusion
 */
HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context);

}  // namespace round_authority
}  // namespace orbital
}  // namespace snake

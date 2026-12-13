#pragma once

#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <variant>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/arena_events.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/scoring_policy.hpp"
#include "snake/state_machine.hpp"

namespace snake {
namespace orbital {
namespace handover_authority {

/**
 * Orbital Handover Authority - owns the evolution of each player's handover chain over a round
 *
 * Owns which orders handed over, the handover bonus each earned and whether it is held or banked, and what
 * choosing a successor would earn a player now. It is nested in the Orbital Round Authority, which decides which
 * steps and transmissions it observes and when the chains end, and banks the bonus it reports. It uses the
 * Orbital Scoring Policy for the bonus of a handover, the Transmission Schedule Policy for the handover window and
 * the Orbital Pacing Policy for the end of the round.
 *
 * Handover chain: a successor H hands over from its predecessor F, the player's order that executed
 * last before H activated, when
 * - F completed (H activated without interrupting it; an idle gap between them is fine),
 * - H was submitted at or after the step that activated F and transmitted at the first opportunity at
 *   or after the step that completed F (Transmission Schedule Policy): so H was chosen in the interval
 *   around F's arrival, from the opportunity before it to the one after it. An order transmitted at an
 *   opportunity on a step's time activates only at a later step (Transmission Schedule Policy), so after F's
 *   completion in that step, and
 * - H replaced no earlier selection before it was transmitted.
 * Whether H hands over is decided when H activates: the handover then counts in the chain, is reported
 * as HandoverGranted and earns the
 * Scoring Policy's bonus for its position in it, held for H like its food points and settled with them when H ends,
 * as the Scoring Policy decides for H's end reason. H's completion opens the window for its own successor; any other
 * ending breaks the chain. An order activating without handing over, an
 * interruption, the player's snake dying (whether or not an order was executing) and the end of the chains
 * break the chain; a rejected order never executed and changes nothing.
 * F's held bonus is settled by F's own ending and is not affected by its successor.
 *
 * The chain is derived from both histories as far as they are known. Transmissions may be learned
 * after the steps they relate to, as when a player-local Order Selection Authority synchronizes late; the
 * chain is then derived again and the difference of the banked bonus is reported when the transmission is
 * learned, so the eventual bonus is the same as if every transmission had been known in time.
 * Chains shown before the histories are complete are provisional. The Arena Authority's history
 * is never rewritten.
 *
 * @esa role Domain Authority
 */

/**
 * @brief An observed arena step as far as the handover chain needs it
 */
struct ObservedStep {
  StepId at;
  std::vector<ActivationOutcome> activations;
  ArenaEvents events;
  std::set<PlayerId> alive;  // Players whose snake survived the step
};

/**
 * @brief A handover the Handover Authority counted
 */
struct HandoverGranted {
  PlayerId player;
  OrderNumber order;  // The successor that took over
  int chain;          // Its position in the chain
  int bonus;          // Bonus held for it until it ends

  bool operator==(const HandoverGranted& other) const noexcept {
    return player == other.player && order == other.order && chain == other.chain && bonus == other.bonus;
  }
};

// Representation of the chains that State holds: not part of the Authority's contract
namespace detail {

/**
 * @brief State of a player's chain in which no order is left that a successor could hand over from
 */
struct NoPredecessorState {
  std::optional<StepId> last_activation;  // Activation of the player's last executed order, if any
};

/**
 * @brief State of a player's chain while one of the player's orders executes
 */
struct ExecutingState {
  OrderNumber order;
  StepId activated_at;
  int bonus_held;  // Handover bonus held for the order until it ends
};

/**
 * @brief State of a player's chain after the player's last executed order completed, while no other order activated
 *        since and the snake lives: a successor can hand over from that order
 */
struct CompletedState {
  StepId activated_at;
  StepId completed_at;
};

/**
 * @brief What a player's order activating next could hand over from
 */
using ChainState = std::variant<NoPredecessorState, ExecutingState, CompletedState>;

/**
 * @brief Data of a player's chain that every state shares: what the chain accumulates over the round
 */
struct ChainData {
  int length{0};                                     // Consecutive handovers of the current chain
  int bonus_banked{0};                               // Handover bonus banked so far over the whole round
  std::map<OrderNumber, HandoverGranted> handovers;  // Every handover counted over the round, by successor
};

/**
 * @brief A player's handover chain as derived from the known histories
 */
using Chain = fsm::ExtendedState<ChainData, ChainState>;

}  // namespace detail

struct View;
enum class HandoverProspect;
struct ProspectContext;

/**
 * @brief Handover chains owned by the Orbital Handover Authority
 *
 * A value that callers store, pass and replace with the results of the transitions below. Its
 * fields are private: the chains are read through the queries and evolve only through the
 * transitions.
 */
class State {
 private:
  // Histories the chains are derived from
  std::map<PlayerId, std::vector<OrderTransmitted>> transmissions_;  // Learned transmissions per player
  std::vector<ObservedStep> steps_;                                  // Observed steps, in step order
  std::map<PlayerId, detail::Chain> chains_;                         // Derived chain per player
  bool ended_{false};                                                // Set once the chains ended

  // Construction
  friend State startChains(const std::vector<PlayerId>& players);

  // Transitions
  friend std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeStep(
      State state, const ObservedStep& step);
  friend std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeTransmission(
      State state, const OrderTransmitted& transmitted);
  friend std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state);

  // Queries
  friend View view(const State& state);
  friend HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

/**
 * @brief Start the players' handover chains
 *
 * @param players Players taking part, each without a handover
 * @return Chains of the players, none of them ended
 */
State startChains(const std::vector<PlayerId>& players);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * @brief Follow one arena step in every player's chain
 *
 * Activations of the step count as handovers as far as the activating orders' transmissions are
 * known; see observeTransmission for transmissions learned later. Steps observed after the chains ended
 * change nothing.
 *
 * Admitted input: every step exactly once, in step order, with its events in the order the Arena Authority
 * reported them.
 *
 * @param state Current chains
 * @param step The observed step
 * @return Tuple of (updated chains, handovers counted with this step, handover bonus banked with this step per
 *         player)
 */
std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeStep(
    State state, const ObservedStep& step);

/**
 * @brief Learn that a player's order was transmitted
 *
 * The transmission counts with its own submission step, whenever it is learned. If steps already
 * observed show that the order took over as a handover, the handover is counted now and its bonus is
 * held or, if the order already completed, banked; if it changes which
 * order preceded a counted handover, that bonus is withdrawn: banked negatively. Transmissions learned after the
 * chains ended or of a player without a chain change nothing. An order's transmission counts once: a later record
 * for an already known order, also with other steps, changes nothing, so a submission step cannot be
 * rewritten by resending.
 *
 * Admitted input: transmissions of the round the steps belong to, in any order relative to the steps.
 *
 * @param state Current chains
 * @param transmitted The transmission
 * @return Tuple of (updated chains, handovers counted now, change of the handover bonus banked per player)
 */
std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeTransmission(
    State state, const OrderTransmitted& transmitted);

/**
 * @brief End every chain
 *
 * Every chain breaks, and the handover bonus held for orders still executing is settled as the Scoring Policy
 * decides for orders the end of the round ends. Ended chains stay ended: later steps and transmissions change
 * nothing, and no handover is in prospect.
 *
 * @param state Current chains
 * @return Tuple of (ended chains, handover bonus banked with the end per player)
 */
std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

/**
 * @brief A player's handover chain
 */
struct PlayerChain {
  int length;      // Consecutive handovers of the current chain
  int bonus_held;  // Handover bonus of the executing order that counts only if it completes
  int next_bonus;  // Bonus the next handover of the chain would earn
};

/**
 * @brief Projection of the chains for presentation
 */
struct View {
  std::map<PlayerId, PlayerChain> players;
};

/**
 * @brief Project the chains
 *
 * @param state Current chains
 * @return The chain of every player
 */
View view(const State& state);

/**
 * @brief What choosing a successor would earn a player now
 */
enum class HandoverProspect {
  NONE,            // No handover window is open, or nothing chosen now could hand over
  CHOOSE_NOW,      // A successor chosen now would hand over
  SUCCESSOR_READY  // The selected successor hands over if it takes over as expected
};

/**
 * @brief What the other owners know about a player's orders, as the handover prospect needs it
 */
struct ProspectContext {
  StepId now;                                 // Current step, not before the last observed step
  std::optional<StepId> expected_completion;  // Step at which the executing order is expected to complete
  std::optional<StepId> selected_at;          // Submission step of the selected, not yet transmitted order
  bool selection_replaced{false};             // Whether that selection replaced an earlier one
  bool transmission_pending{false};           // Whether a transmitted order waits for activation
};

/**
 * @brief What choosing a successor would earn a player now
 *
 * The predecessor is the executing order, completing as expected, or else the last completed order
 * while its completion is open. A choice made now hands over if the opportunity of its submission is the
 * first opportunity after that completion (both Transmission Schedule Policy): the window. The
 * round concludes at the end of its duration (Pacing Policy) before anything is transmitted then, so a window whose
 * opportunity falls at or after that end offers nothing. A transmitted order waiting for activation takes over first,
 * so nothing chosen now hands over from the predecessor. A selection hands over only if it replaced none and was
 * submitted at or after the predecessor's activation, as for a counted handover.
 *
 * @param state Current chains
 * @param player The player
 * @param context The player's orders and current step as the other owners know them
 * @return NONE once the chains ended, for a player without a chain, outside the window and when nothing chosen now
 *         could hand over; CHOOSE_NOW in the window without a selection; SUCCESSOR_READY for a qualifying selection
 */
HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context);

}  // namespace handover_authority
}  // namespace orbital
}  // namespace snake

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
 * The chains are derived from both histories as far as they are known, so a transmission learned after its steps
 * earns the same bonus as one known in time; chains reported before then are provisional.
 *
 * @esa role Domain Authority
 */

struct ObservedStep {
  StepId at;
  std::vector<ActivationOutcome> activations;
  ArenaEvents events;
  std::set<PlayerId> alive;  // Players whose snake survived the step
};

struct HandoverGranted {
  PlayerId player;
  OrderNumber order;  // The successor that took over
  int chain;          // Its position in the chain
  int bonus;          // Held for the successor until it ends

  bool operator==(const HandoverGranted& other) const noexcept {
    return player == other.player && order == other.order && chain == other.chain && bonus == other.bonus;
  }
};

// Representation of the chains that State holds: not part of the Authority's contract
namespace detail {

struct NoPredecessorState {
  std::optional<StepId> last_activation;
};

struct ExecutingState {
  OrderNumber order;
  StepId activated_at;
  int bonus_held;
};

struct CompletedState {
  StepId activated_at;
  StepId completed_at;
};

using ChainState = std::variant<NoPredecessorState, ExecutingState, CompletedState>;

struct ChainData {
  int length{0};                                     // Consecutive handovers of the current chain
  int bonus_banked{0};                               // Over the whole round
  std::map<OrderNumber, HandoverGranted> handovers;  // Every handover counted over the round, by successor
};

using Chain = fsm::ExtendedState<ChainData, ChainState>;

}  // namespace detail

struct View;
enum class HandoverProspect;
struct ProspectContext;

class State {
 private:
  std::map<PlayerId, std::vector<OrderTransmitted>> transmissions_;
  std::vector<ObservedStep> steps_;  // In step order
  std::map<PlayerId, detail::Chain> chains_;
  bool ended_{false};

  friend State startChains(const std::vector<PlayerId>& players);

  friend std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeStep(
      State state, const ObservedStep& step);
  friend std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeTransmission(
      State state, const OrderTransmitted& transmitted);
  friend std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state);

  friend View view(const State& state);
  friend HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context);
};

// Construction

State startChains(const std::vector<PlayerId>& players);

// Transitions

/**
 * Admitted input: every step exactly once, in step order, with its events in the order the Arena Authority
 * reported them.
 *
 * @return Tuple of (updated chains, handovers counted with this step, handover bonus banked with this step per
 *         player)
 */
std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeStep(
    State state, const ObservedStep& step);

/**
 * Admitted input: transmissions of the round the steps belong to, in any order relative to the steps.
 *
 * @return Tuple of (updated chains, handovers counted now, change of the handover bonus banked per player; a
 *         withdrawn handover is banked negatively)
 */
std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeTransmission(
    State state, const OrderTransmitted& transmitted);

/**
 * @return Tuple of (ended chains, handover bonus banked with the end per player)
 */
std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state);

// Queries

struct PlayerChain {
  int length;      // Consecutive handovers of the current chain
  int bonus_held;  // Of the executing order, until it ends
  int next_bonus;  // Bonus the next handover of the chain would earn
};

struct View {
  std::map<PlayerId, PlayerChain> players;
};

View view(const State& state);

/**
 * @brief What choosing a successor would earn a player now
 */
enum class HandoverProspect {
  NONE,            // No handover window is open, or nothing chosen now could hand over
  CHOOSE_NOW,      // A successor chosen now would hand over
  SUCCESSOR_READY  // The selected successor hands over if it takes over as expected
};

struct ProspectContext {
  StepId now;                                 // Not before the last observed step
  std::optional<StepId> expected_completion;  // Of the executing order
  std::optional<StepId> selected_at;          // Submission step of the selected, not yet transmitted order
  bool selection_replaced{false};             // Whether that selection replaced an earlier one
  bool transmission_pending{false};           // Whether a transmitted order waits for activation
};

HandoverProspect handoverProspect(const State& state, const PlayerId& player, const ProspectContext& context);

}  // namespace handover_authority
}  // namespace orbital
}  // namespace snake

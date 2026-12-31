#pragma once

#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/arena_events.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/scoring_policy.hpp"

namespace snake {
namespace orbital {
namespace handover_authority {

/**
 * Orbital Handover Authority - owns each player's handover chain over a round: which orders handed over, the bonus each
 * earned and whether it is held or banked, and what choosing a successor would earn a player now
 *
 * It does not decide which steps and transmissions it observes or when the chains end (Round Authority), what a
 * handover is worth (Scoring Policy) or when the opportunities are (Transmission Schedule Policy).
 *
 * @esa role Domain Authority
 */

struct ObservedStep {
  StepId at;
  std::vector<ActivationOutcome> activations;
  ArenaEvents events;
  std::set<PlayerId> alive;
};

struct HandoverGranted {
  PlayerId player;
  OrderNumber successor{};
  int position_in_chain{};
  int bonus{};

  bool operator==(const HandoverGranted& other) const noexcept {
    return player == other.player && successor == other.successor && position_in_chain == other.position_in_chain &&
           bonus == other.bonus;
  }
};

struct Chain {
  int length{0};
  int bonus_banked{0};
  int bonus_held{0};
  std::optional<StepId> completion_open_to_successor;
  std::optional<StepId> last_activated_at;
  std::map<OrderNumber, HandoverGranted> handovers_by_successor;
};

struct View;
enum class HandoverOutlook;
struct OutlookContext;

class State {
 private:
  std::map<PlayerId, std::vector<OrderTransmitted>> learned_transmissions_;
  std::vector<ObservedStep> observed_steps_;
  std::map<PlayerId, Chain> chains_;
  bool ended_{false};

  friend State startChains(const std::vector<PlayerId>& players);

  friend std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeStep(
      State state, const ObservedStep& step);
  friend std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeTransmission(
      State state, const OrderTransmitted& transmitted);
  friend std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state);

  friend View view(const State& state);
  friend HandoverOutlook handoverOutlook(const State& state, const PlayerId& player, const OutlookContext& context);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

State startChains(const std::vector<PlayerId>& players);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * Admitted input: every step exactly once, in step order, with its events in the order the Arena Authority reported
 * them.
 */
std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeStep(
    State state, const ObservedStep& step);

/**
 * Admitted input: transmissions of the round the steps belong to, in any order relative to the steps.
 *
 * If every transmission is learned before the chains end, the bonus banked in the end is the same as if each had been
 * learned before the steps. Until then the chains are provisional, and a bonus already banked can be withdrawn.
 */
std::tuple<State, std::vector<HandoverGranted>, std::vector<scoring_policy::Bank>> observeTransmission(
    State state, const OrderTransmitted& transmitted);

std::tuple<State, std::vector<scoring_policy::Bank>> endChains(State state);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

struct PlayerChain {
  int length;
  int bonus_held;
  int next_bonus;
};

struct View {
  std::map<PlayerId, PlayerChain> players;
};

View view(const State& state);

enum class HandoverOutlook {
  NONE,
  CHOOSE_NOW,
  SUCCESSOR_READY,
};

struct OutlookContext {
  StepId now{};  // Not before the last observed step
  std::optional<StepId> expected_completion;
  std::optional<StepId> selection_submitted_at;
  bool selection_replaced_another{false};
  bool transmitted_order_waiting{false};
};

HandoverOutlook handoverOutlook(const State& state, const PlayerId& player, const OutlookContext& context);

}  // namespace handover_authority
}  // namespace orbital
}  // namespace snake

#pragma once

#include <optional>
#include <tuple>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"

namespace snake {
namespace orbital {
namespace platform {
namespace phone_fact_reception_authority {

/**
 * Phone Fact Reception Authority - owns which of a phone's facts take effect on arrival, and which transmissions of a
 * round wait for their step
 *
 * It does not decide whether a waiting transmission takes part in a step (Transmission Participation Policy) or whether
 * its order activates (Arena Authority).
 *
 * @esa role Platform Authority
 */

enum class Rejection {
  ROUND_NOT_STARTED,
  ROUND_CONCLUDED,
};

struct LateTransmission {
  OrderTransmitted transmitted;
  StepId step{};

  bool operator==(const LateTransmission& other) const noexcept {
    return transmitted == other.transmitted && step == other.step;
  }
};

struct SupersededTransmission {
  OrderTransmitted transmitted;
  OrderNumber by{};
  StepId step{};

  bool operator==(const SupersededTransmission& other) const noexcept {
    return transmitted == other.transmitted && by == other.by && step == other.step;
  }
};

struct DiscardedTransmission {
  OrderTransmitted transmitted;

  bool operator==(const DiscardedTransmission& other) const noexcept { return transmitted == other.transmitted; }
};

class State {
 private:
  State() = default;

  std::vector<OrderTransmitted> waiting_;
  bool started_{false};
  bool concluded_{false};

  friend State initial();

  friend State startRound(State state);
  friend std::tuple<State, std::optional<Rejection>> receive(State state, const OrderTransmitted& transmitted);
  friend std::tuple<State, std::vector<Order>, std::vector<LateTransmission>, std::vector<SupersededTransmission>>
  takeOrdersForStep(State state, StepId step);
  friend std::tuple<State, std::vector<DiscardedTransmission>> conclude(State state);

  friend std::optional<Rejection> receive(const State& state, const OrderSubmitted& submitted);
  friend std::vector<OrderTransmitted> waiting(const State& state);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

State initial();

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

State startRound(State state);

/**
 * Admitted input: transmissions of one round, as the Link Delivery Guarantee delivers them; in any order across players
 * and relative to the steps whose orders were taken.
 */
std::tuple<State, std::optional<Rejection>> receive(State state, const OrderTransmitted& transmitted);

/**
 * Admitted input: every step of the round from the first on, each exactly once, in step order and without gaps.
 *
 * Only the orders are to be tried for activation; the late ones are among them, and the late and the superseded
 * transmissions are only for reporting.
 */
std::tuple<State, std::vector<Order>, std::vector<LateTransmission>, std::vector<SupersededTransmission>>
takeOrdersForStep(State state, StepId step);

std::tuple<State, std::vector<DiscardedTransmission>> conclude(State state);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

/**
 * Admitted input: submission records of one round, as the Link Delivery Guarantee delivers them.
 */
std::optional<Rejection> receive(const State& state, const OrderSubmitted& submitted);

std::vector<OrderTransmitted> waiting(const State& state);

}  // namespace phone_fact_reception_authority
}  // namespace platform
}  // namespace orbital
}  // namespace snake

#pragma once

#include <map>
#include <optional>
#include <tuple>
#include <vector>

#include "domain/orbital/order.hpp"

namespace snake {
namespace orbital {
namespace order_selection_authority {

/**
 * Order Selection Authority - owns the numbers of a player's orders and which order the player has selected until it is
 * transmitted
 *
 * It does not decide when the opportunities are (Transmission Schedule Policy), what happens to a transmitted order
 * (Arena Authority) or points (Round Authority).
 *
 * @esa role Domain Authority
 */

struct Selection {
  Order order;
  StepId submitted_at{};
  std::optional<OrderNumber> replaced;

  bool operator==(const Selection& other) const {
    return order == other.order && submitted_at == other.submitted_at && replaced == other.replaced;
  }
};

struct Submission;
struct View;

class State {
 private:
  RoundId round_{};
  std::map<PlayerId, int> submitted_count_;
  std::map<PlayerId, Selection> selections_;

  friend State startRound(RoundId round);

  friend std::tuple<State, OrderSubmitted> submit(State state, const Submission& submission);
  friend std::tuple<State, std::vector<OrderTransmitted>> transmit(State state, StepId at);
  friend State cancel(State state);

  friend View view(const State& state);
};

struct Submission {
  PlayerId player;
  Point target;
  StepId submitted_at;
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

State startRound(RoundId round);

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

std::tuple<State, OrderSubmitted> submit(State state, const Submission& submission);

/**
 * Admitted input: the step of an opportunity.
 */
std::tuple<State, std::vector<OrderTransmitted>> transmit(State state, StepId at);

State cancel(State state);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

struct View {
  std::map<PlayerId, Selection> selections;
};

View view(const State& state);

}  // namespace order_selection_authority
}  // namespace orbital
}  // namespace snake

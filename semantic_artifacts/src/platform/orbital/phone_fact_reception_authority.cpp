#include "platform/orbital/phone_fact_reception_authority.hpp"

#include <map>
#include <optional>
#include <utility>
#include <variant>

#include "platform/orbital/transmission_participation_policy.hpp"

namespace snake {
namespace orbital {
namespace platform {
namespace phone_fact_reception_authority {

namespace {

using transmission_participation_policy::Participation;
using transmission_participation_policy::Superseded;
using transmission_participation_policy::TakesPartLate;
using transmission_participation_policy::Waits;

Order orderOf(const OrderTransmitted& transmitted) {
  return Order{transmitted.round, transmitted.order, transmitted.player, transmitted.target};
}

// A fact takes effect only while the round runs
std::optional<Rejection> rejectionIfAny(bool started, bool concluded) {
  if (!started) {
    return Rejection::ROUND_NOT_STARTED;
  }
  if (concluded) {
    return Rejection::ROUND_CONCLUDED;
  }
  return std::nullopt;
}

}  // namespace

State initial() { return State{}; }

State startRound(State state) {
  state.started_ = true;
  return state;
}

std::tuple<State, std::optional<Rejection>> receive(State state, const OrderTransmitted& transmitted) {
  const std::optional<Rejection> rejection = rejectionIfAny(state.started_, state.concluded_);
  if (!rejection) {
    state.waiting_.push_back(transmitted);
  }
  return {std::move(state), rejection};
}

std::tuple<State, std::vector<Order>, std::vector<LateTransmission>, std::vector<SupersededTransmission>>
takeOrdersForStep(State state, StepId step) {
  std::vector<OrderTransmitted> still_waiting;
  std::map<PlayerId, Order> taken;
  std::vector<LateTransmission> late;
  std::vector<SupersededTransmission> superseded;
  for (const OrderTransmitted& sent : state.waiting_) {
    const Participation participation = transmission_participation_policy::participationOf(sent, state.waiting_, step);
    if (std::holds_alternative<Waits>(participation)) {
      still_waiting.push_back(sent);
    } else if (const auto* newer = std::get_if<Superseded>(&participation)) {
      superseded.push_back(SupersededTransmission{sent, newer->by, step});
    } else {
      taken.emplace(sent.player, orderOf(sent));
      if (std::holds_alternative<TakesPartLate>(participation)) {
        late.push_back(LateTransmission{sent, step});
      }
    }
  }
  state.waiting_ = std::move(still_waiting);

  std::vector<Order> orders;
  orders.reserve(taken.size());
  for (const auto& [player, order] : taken) {
    orders.push_back(order);
  }
  return {std::move(state), std::move(orders), std::move(late), std::move(superseded)};
}

std::tuple<State, std::vector<DiscardedTransmission>> conclude(State state) {
  std::vector<DiscardedTransmission> discarded;
  discarded.reserve(state.waiting_.size());
  for (const OrderTransmitted& sent : state.waiting_) {
    discarded.push_back(DiscardedTransmission{sent});
  }
  state.waiting_.clear();
  state.concluded_ = true;
  return {std::move(state), std::move(discarded)};
}

std::optional<Rejection> receive(const State& state, const OrderSubmitted& /* submitted */) {
  return rejectionIfAny(state.started_, state.concluded_);
}

std::vector<OrderTransmitted> waiting(const State& state) { return state.waiting_; }

}  // namespace phone_fact_reception_authority
}  // namespace platform
}  // namespace orbital
}  // namespace snake

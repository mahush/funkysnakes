#pragma once

// Mechanics of the Orbital Round Authority: plumbing that makes no gameplay decision.
// Private to the Authority's implementation; scoring triggers, settlement and conclusion stay in round_authority.cpp.

#include <map>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "domain/orbital/round_authority.hpp"
#include "domain/orbital/scoring_policy.hpp"

namespace snake {
namespace orbital {
namespace round_authority {
namespace mechanics {

// ============================================================================
// Point accumulation - adds what a point effect names
// ============================================================================

inline Scores applyEffect(Scores scores, const scoring_policy::Bank& bank) {
  scores.banked[bank.player] += bank.points;
  return scores;
}

inline Scores applyEffect(Scores scores, const scoring_policy::Hold& hold) {
  scores.held[hold.player][hold.order] += hold.points;
  return scores;
}

inline Scores applyEffect(Scores scores, const scoring_policy::PointEffect& effect) {
  return std::visit([&scores](const auto& item) { return applyEffect(std::move(scores), item); }, effect);
}

// ============================================================================
// Held points - lookup and removal per player and order
// ============================================================================

// Remove the points held for an order; return them, or nothing if none are held for it
inline std::pair<Scores, std::optional<int>> takeHeld(Scores scores, const PlayerId& player, OrderNumber order) {
  auto player_held = scores.held.find(player);
  if (player_held == scores.held.end()) {
    return {std::move(scores), std::nullopt};
  }
  auto held = player_held->second.find(order);
  if (held == player_held->second.end()) {
    return {std::move(scores), std::nullopt};
  }
  const int points = held->second;
  player_held->second.erase(held);
  if (player_held->second.empty()) {
    scores.held.erase(player_held);
  }
  return {std::move(scores), points};
}

// Every order that holds points, with its player
inline std::vector<std::pair<PlayerId, OrderNumber>> heldOrders(const Scores& scores) {
  std::vector<std::pair<PlayerId, OrderNumber>> orders;
  for (const auto& [player, player_held] : scores.held) {
    for (const auto& [order, points] : player_held) {
      orders.emplace_back(player, order);
    }
  }
  return orders;
}

// ============================================================================
// Observed histories - selection and indexing
// ============================================================================

// A player's order activations among a step's activation outcomes, in order
inline std::vector<OrderActivated> activationsOf(const PlayerId& player,
                                                 const std::vector<ActivationOutcome>& outcomes) {
  std::vector<OrderActivated> activations;
  for (const ActivationOutcome& outcome : outcomes) {
    const auto* activated = std::get_if<OrderActivated>(&outcome);
    if (activated != nullptr && activated->player == player) {
      activations.push_back(*activated);
    }
  }
  return activations;
}

// A player's order endings among a step's events, in order
inline std::vector<OrderEnded> endingsOf(const PlayerId& player, const ArenaEvents& events) {
  std::vector<OrderEnded> endings;
  for (const ArenaEvent& event : events) {
    const auto* ended = std::get_if<OrderEnded>(&event);
    if (ended != nullptr && ended->player == player) {
      endings.push_back(*ended);
    }
  }
  return endings;
}

using Transmissions = std::map<PlayerId, std::vector<OrderTransmitted>>;

// A player's learned transmissions; none if none are known
inline const std::vector<OrderTransmitted>& transmissionsOf(const Transmissions& transmissions,
                                                            const PlayerId& player) {
  static const std::vector<OrderTransmitted> NONE;
  auto transmitted = transmissions.find(player);
  return transmitted == transmissions.end() ? NONE : transmitted->second;
}

// Transmissions by their order; the first record of an order counts
inline std::map<OrderNumber, OrderTransmitted> byOrder(const std::vector<OrderTransmitted>& transmitted) {
  std::map<OrderNumber, OrderTransmitted> transmissions;
  for (const OrderTransmitted& transmission : transmitted) {
    transmissions.emplace(transmission.order, transmission);
  }
  return transmissions;
}

}  // namespace mechanics
}  // namespace round_authority
}  // namespace orbital
}  // namespace snake

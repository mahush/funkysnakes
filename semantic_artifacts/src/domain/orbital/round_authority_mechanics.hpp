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

}  // namespace mechanics
}  // namespace round_authority
}  // namespace orbital
}  // namespace snake

#pragma once

// Mechanics of the Orbital Handover Authority: plumbing that makes no gameplay decision.
// Private to the Authority's implementation; the handover chain's transitions and rules stay in
// handover_authority.cpp, which takes generic container operations from snake/container_utils.hpp.

#include <optional>
#include <variant>

#include "domain/orbital/handover_authority.hpp"

namespace snake {
namespace orbital {
namespace handover_authority {
namespace mechanics {

// ============================================================================
// Phase readings - the data a chain phase carries, read the same way in every phase
// ============================================================================

// Activation of the player's last executed order, if any
inline std::optional<StepId> lastActivationOf(const ChainPhase& phase) {
  if (const auto* executing = std::get_if<Executing>(&phase)) {
    return executing->activated_at;
  }
  if (const auto* completed = std::get_if<Completed>(&phase)) {
    return completed->activated_at;
  }
  return std::get<NoPredecessor>(phase).last_activation;
}

// Handover bonus held for the executing order; no other phase holds one
inline int heldBonusOf(const ChainPhase& phase) {
  const auto* executing = std::get_if<Executing>(&phase);
  return executing ? executing->bonus_held : 0;
}

// Completion of the player's last executed order while the chain is in Completed
inline std::optional<StepId> openCompletionOf(const ChainPhase& phase) {
  const auto* completed = std::get_if<Completed>(&phase);
  return completed ? std::optional<StepId>{completed->completed_at} : std::nullopt;
}

}  // namespace mechanics
}  // namespace handover_authority
}  // namespace orbital
}  // namespace snake

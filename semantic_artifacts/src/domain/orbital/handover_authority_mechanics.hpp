#pragma once

// Mechanics of the Orbital Handover Authority: plumbing that makes no gameplay decision.
// Private to the Authority's implementation; the handover chain's transitions and rules stay in
// handover_authority.cpp, which takes generic container operations from snake/container_utils.hpp and its
// state machine from snake/state_machine.hpp.

#include <optional>
#include <variant>

#include "domain/orbital/handover_authority.hpp"

namespace snake {
namespace orbital {
namespace handover_authority {
namespace mechanics {

// ============================================================================
// State readings - the data a chain state carries, read the same way in every state
// ============================================================================

// Activation of the player's last executed order, if any
inline std::optional<StepId> lastActivationOf(const detail::ChainState& state) {
  if (const auto* executing = std::get_if<detail::ExecutingState>(&state)) {
    return executing->activated_at;
  }
  if (const auto* completed = std::get_if<detail::CompletedState>(&state)) {
    return completed->activated_at;
  }
  return std::get<detail::NoPredecessorState>(state).last_activation;
}

// Handover bonus held for the executing order; no other state holds one
inline int heldBonusOf(const detail::ChainState& state) {
  const auto* executing = std::get_if<detail::ExecutingState>(&state);
  return executing ? executing->bonus_held : 0;
}

// Completion of the player's last executed order while the chain is in CompletedState
inline std::optional<StepId> openCompletionOf(const detail::ChainState& state) {
  const auto* completed = std::get_if<detail::CompletedState>(&state);
  return completed ? std::optional<StepId>{completed->completed_at} : std::nullopt;
}

}  // namespace mechanics
}  // namespace handover_authority
}  // namespace orbital
}  // namespace snake

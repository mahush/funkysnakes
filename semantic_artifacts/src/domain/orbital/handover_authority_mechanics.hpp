#pragma once

// Mechanics of the Orbital Handover Authority: plumbing that makes no gameplay decision

#include <optional>
#include <variant>

#include "domain/orbital/handover_authority.hpp"

namespace snake {
namespace orbital {
namespace handover_authority {
namespace mechanics {

inline std::optional<StepId> lastActivationOf(const detail::ChainState& state) {
  if (const auto* executing = std::get_if<detail::ExecutingState>(&state)) {
    return executing->activated_at;
  }
  if (const auto* completed = std::get_if<detail::CompletedState>(&state)) {
    return completed->activated_at;
  }
  return std::get<detail::NoPredecessorState>(state).last_activation;
}

inline int heldBonusOf(const detail::ChainState& state) {
  const auto* executing = std::get_if<detail::ExecutingState>(&state);
  return executing ? executing->bonus_held : 0;
}

inline std::optional<StepId> openCompletionOf(const detail::ChainState& state) {
  const auto* completed = std::get_if<detail::CompletedState>(&state);
  return completed ? std::optional<StepId>{completed->completed_at} : std::nullopt;
}

}  // namespace mechanics
}  // namespace handover_authority
}  // namespace orbital
}  // namespace snake

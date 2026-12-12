#pragma once

// Mechanics of the Orbital Round Authority: plumbing that makes no gameplay decision.
// Private to the Authority's implementation; scoring triggers, settlement and conclusion stay in round_authority.cpp,
// which takes generic container operations from snake/container_utils.hpp.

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

inline Scores applyEffects(Scores scores, const std::vector<scoring_policy::Bank>& banks) {
  for (const scoring_policy::Bank& bank : banks) {
    scores = applyEffect(std::move(scores), bank);
  }
  return scores;
}

}  // namespace mechanics
}  // namespace round_authority
}  // namespace orbital
}  // namespace snake

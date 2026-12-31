#pragma once

#include <optional>

#include "domain/orbital/game_boundary.hpp"

namespace snake {
namespace orbital {
namespace admission_policy {

using game_boundary::StartRejectionReason;
using game_boundary::SubmissionRejectionReason;

/**
 * Admission Policy - decides which players' interactions a game admits in each of its phases
 *
 * It does not decide whether the game is running or concluded (Round Authority), or what an admitted interaction does.
 *
 * @esa role Domain Policy
 */

enum class GamePhase {
  NOT_STARTED,
  RUNNING,
  CONCLUDED,
};

constexpr std::optional<StartRejectionReason> startRejectionIn(GamePhase phase) {
  if (phase == GamePhase::NOT_STARTED) {
    return std::nullopt;
  }
  return StartRejectionReason::ALREADY_STARTED;
}

constexpr std::optional<SubmissionRejectionReason> submissionRejectionIn(GamePhase phase) {
  switch (phase) {
    case GamePhase::NOT_STARTED:
      return SubmissionRejectionReason::NOT_STARTED;
    case GamePhase::RUNNING:
      return std::nullopt;
    case GamePhase::CONCLUDED:
      return SubmissionRejectionReason::CONCLUDED;
  }
  return SubmissionRejectionReason::CONCLUDED;
}

}  // namespace admission_policy
}  // namespace orbital
}  // namespace snake

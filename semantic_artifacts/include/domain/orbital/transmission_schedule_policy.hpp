#pragma once

#include <chrono>
#include <vector>

#include "domain/orbital/identities.hpp"
#include "domain/orbital/pacing_policy.hpp"

namespace snake {
namespace orbital {
namespace transmission_schedule_policy {

/**
 * Transmission Schedule Policy - decides when the uplink offers an opportunity, and what comes first within a step: the
 * movement, then the opportunity, then the submissions
 *
 * It does not decide what is sent at an opportunity (Order Selection Authority).
 *
 * @esa role Domain Policy
 */

constexpr std::chrono::milliseconds INTERVAL_AT_ROUND_END{500};
constexpr std::chrono::milliseconds INTERVAL_AT_ROUND_START{4000};
constexpr StepId FIRST_OPPORTUNITY{1};

constexpr int divideRoundingHalfUp(std::chrono::milliseconds::rep dividend, std::chrono::milliseconds::rep divisor) {
  return static_cast<int>((dividend + (divisor / 2)) / divisor);
}

constexpr int intervalAfter(StepId opportunity) {
  const std::chrono::milliseconds::rep time_limit = std::chrono::milliseconds{pacing_policy::ROUND_TIME_LIMIT}.count();
  const StepId elapsed = opportunity < pacing_policy::LAST_STEP ? opportunity : pacing_policy::LAST_STEP;
  const std::chrono::milliseconds::rep interval_scaled_by_time_limit =
      (INTERVAL_AT_ROUND_START.count() * time_limit) -
      ((INTERVAL_AT_ROUND_START - INTERVAL_AT_ROUND_END).count() * pacing_policy::timeOfStep(elapsed).count());
  const std::chrono::milliseconds::rep step_scaled_by_time_limit = pacing_policy::STEP_INTERVAL.count() * time_limit;
  const int steps = divideRoundingHalfUp(interval_scaled_by_time_limit, step_scaled_by_time_limit);
  return steps < 1 ? 1 : steps;
}

constexpr StepId firstOpportunityFrom(StepId at) {
  StepId opportunity = FIRST_OPPORTUNITY;
  while (opportunity < at) {
    opportunity = StepId{opportunity.value + intervalAfter(opportunity)};
  }
  return opportunity;
}

constexpr StepId nextOpportunityAfter(StepId at) { return firstOpportunityFrom(StepId{at.value + 1}); }

constexpr bool isOpportunity(StepId at) { return firstOpportunityFrom(at) == at; }

constexpr StepId scheduledStepOf(StepId transmitted_in) { return StepId{transmitted_in.value + 1}; }

constexpr bool takesPartIn(StepId transmitted_in, StepId step) { return step == scheduledStepOf(transmitted_in); }

constexpr StepId firstOpportunityAfterCompletion(StepId completed_in) { return firstOpportunityFrom(completed_in); }

constexpr StepId opportunityOfSubmission(StepId submitted_in) { return nextOpportunityAfter(submitted_in); }

inline const std::vector<StepId>& opportunitiesOfRound() {
  static const std::vector<StepId> OPPORTUNITIES = [] {
    std::vector<StepId> result;
    for (StepId opportunity = FIRST_OPPORTUNITY; opportunity <= pacing_policy::LAST_STEP;
         opportunity = nextOpportunityAfter(opportunity)) {
      result.push_back(opportunity);
    }
    return result;
  }();
  return OPPORTUNITIES;
}

}  // namespace transmission_schedule_policy
}  // namespace orbital
}  // namespace snake

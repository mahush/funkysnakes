#pragma once

#include <variant>
#include <vector>

#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"

namespace snake {
namespace orbital {
namespace platform {
namespace transmission_participation_policy {

/**
 * Transmission Participation Policy - decides whether a waiting transmission takes part in a step, also a late one
 *
 * It does not decide which step a transmission is scheduled for (Transmission Schedule Policy).
 *
 * @esa role Platform Policy
 */

struct Waits {
  bool operator==(const Waits& /*other*/) const noexcept { return true; }
};

struct TakesPart {
  bool operator==(const TakesPart& /*other*/) const noexcept { return true; }
};

struct TakesPartLate {
  bool operator==(const TakesPartLate& /*other*/) const noexcept { return true; }
};

struct Superseded {
  OrderNumber by;

  bool operator==(const Superseded& other) const noexcept { return by == other.by; }
};

using Participation = std::variant<Waits, TakesPart, TakesPartLate, Superseded>;

/**
 * Admitted input: every waiting transmission of the round, the candidate among them, in any order.
 */
Participation participationOf(const OrderTransmitted& candidate,
                              const std::vector<OrderTransmitted>& waiting,
                              StepId step);

}  // namespace transmission_participation_policy
}  // namespace platform
}  // namespace orbital
}  // namespace snake

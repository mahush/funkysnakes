#pragma once

#include <map>
#include <string>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/arena_events.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/round_authority.hpp"
#include "orbital_loopback/host_composition.hpp"
#include "platform/orbital/phone_fact_reception_authority.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * Observations of Orbital runs: what the players' devices and the host of a realization reported, or what the Domain
 * Application reported for the same players, in one form, so two runs are compared regardless of where they come from
 *
 * Platform code without meaning. The text form spells out one fact per line.
 */

/**
 * @brief What one player's device reported; of the Domain Application, what it reported for that player
 */
struct DeviceObservations {
  std::vector<game_boundary::SubmissionOutcome> outcomes;  // One per tap, in the order of the player's taps
  std::vector<OrderSubmitted> submitted;                   // Submission records, in order
  std::vector<OrderTransmitted> transmitted;               // Transmission records, in order
};

/**
 * @brief The views at the end of a step: the latest ones before the next step ran, or at the end of the run
 */
struct Checkpoint {
  game_boundary::Views views;
  // Steps of the devices' facts that had not reached the host then, and of those that had although they come from a
  // later step; none in the Domain Application, where nothing is in flight
  std::vector<StepId> unsettled;
};

/**
 * @brief What a run reported
 */
struct Observations {
  std::map<PlayerId, DeviceObservations> devices;
  std::vector<game_boundary::StepReport> steps;  // Without transmissions, which are the devices' records
  std::vector<ArenaEvents> ended_with_round;
  std::vector<round_authority::RoundConcluded> conclusions;
  std::map<StepId, Checkpoint> checkpoints;  // By the last step that had run
  Record host;                               // What the host recorded beside its reports; empty for the reference
  // When each link message was sent and delivered; for diagnosis, not compared; empty for the reference
  std::vector<std::string> link_log;
};

// Text form, one fact per line
std::string describe(const OrderSubmitted& submitted);
std::string describe(const OrderTransmitted& transmitted);
std::string describe(const game_boundary::SubmissionOutcome& outcome);
std::string describe(const ActivationOutcome& outcome);
std::string describe(const ArenaEvent& event);
std::string describe(const round_authority::HandoverGranted& handover);
std::string describe(const round_authority::RoundConcluded& concluded);
std::string describe(const SubmissionReceipt& receipt);
std::string describe(const TransmissionReceipt& receipt);
std::string describe(const platform::phone_fact_reception_authority::LateTransmission& late);
std::string describe(const platform::phone_fact_reception_authority::SupersededTransmission& superseded);
std::string describe(const platform::phone_fact_reception_authority::DiscardedTransmission& discarded);

/**
 * @brief The observations as a readable timeline: the devices' records, the steps in which anything happened, the
 *        conclusion and the host's record
 */
std::vector<std::string> describeTimeline(const Observations& observations);

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

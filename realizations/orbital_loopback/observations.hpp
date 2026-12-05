#pragma once

#include <map>
#include <optional>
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
 * @brief What a run showed at the shared screen's end
 */
struct SharedScreenObservations {
  std::map<PlayerId, std::vector<OrderSubmitted>> submitted;      // Submission records per player, in order
  std::map<PlayerId, std::vector<OrderTransmitted>> transmitted;  // Transmission records per player, in order
  std::vector<game_boundary::StepReport> steps;
  std::vector<ArenaEvents> ended_with_round;
  std::vector<round_authority::RoundConcluded> conclusions;
  std::map<StepId, Checkpoint> checkpoints;  // By the last step that had run
};

/**
 * @brief What a run reported: at the players' end, the devices' facts and everything else the players learned, and at
 *        the shared screen's end
 */
struct Observations {
  std::map<PlayerId, DeviceObservations> devices;
  std::vector<game_boundary::StepReport> steps;
  std::vector<ArenaEvents> ended_with_round;
  std::vector<round_authority::RoundConcluded> conclusions;
  std::map<StepId, Checkpoint> checkpoints;  // By the last step that had run
  SharedScreenObservations shared_screen;
  Record host;  // What the host recorded beside its reports; empty for the reference
  // When each link message was sent and delivered; for diagnosis, not compared; empty for the reference
  std::vector<std::string> link_log;
};

/**
 * @brief Observations before anything was reported: an empty device record for each of the players
 */
Observations makeObservations(const std::vector<PlayerId>& players);

/**
 * @brief The players' side of a run: writes what the game reports into observations
 */
class ObservationsRecorder : public game_boundary::PlayersEndOutbound {
 public:
  // checkpoints: whether every views report becomes the checkpoint of the last step that ran
  ObservationsRecorder(Observations& observations, bool checkpoints)
      : observations_{observations}, checkpoints_{checkpoints} {}

  void startRejected(const game_boundary::StartRejected& /*rejected*/) override {}

  void submissionOutcome(const game_boundary::SubmissionOutcome& outcome) override;

  void orderSubmitted(const OrderSubmitted& submitted) override {
    observations_.devices[submitted.player].submitted.push_back(submitted);
  }

  void stepReported(const game_boundary::StepReport& step) override { observations_.steps.push_back(step); }

  void orderTransmitted(const OrderTransmitted& transmitted) override {
    observations_.devices[transmitted.player].transmitted.push_back(transmitted);
  }

  void ordersEndedWithRound(const ArenaEvents& events) override { observations_.ended_with_round.push_back(events); }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    observations_.conclusions.push_back(concluded);
  }

  void viewsUpdated(const game_boundary::Views& views) override {
    latest_ = views;
    if (checkpoints_) {
      observations_.checkpoints.insert_or_assign(lastStep(), Checkpoint{views, {}});
    }
  }

  // The last step that was reported, step 0 before any
  StepId lastStep() const { return observations_.steps.empty() ? StepId{0} : observations_.steps.back().step; }

  const std::optional<game_boundary::Views>& latest() const { return latest_; }

 private:
  Observations& observations_;
  const bool checkpoints_;
  std::optional<game_boundary::Views> latest_;
};

/**
 * @brief The shared screen of a run: writes what the game shows into observations
 */
class SharedScreenRecorder : public game_boundary::SharedScreenEndOutbound {
 public:
  // checkpoints: whether every views report becomes the checkpoint of the last step that ran
  SharedScreenRecorder(SharedScreenObservations& observations, bool checkpoints)
      : observations_{observations}, checkpoints_{checkpoints} {}

  void orderSubmitted(const OrderSubmitted& submitted) override {
    observations_.submitted[submitted.player].push_back(submitted);
  }

  void stepReported(const game_boundary::StepReport& step) override { observations_.steps.push_back(step); }

  void orderTransmitted(const OrderTransmitted& transmitted) override {
    observations_.transmitted[transmitted.player].push_back(transmitted);
  }

  void ordersEndedWithRound(const ArenaEvents& events) override { observations_.ended_with_round.push_back(events); }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    observations_.conclusions.push_back(concluded);
  }

  void viewsUpdated(const game_boundary::Views& views) override {
    latest_ = views;
    if (checkpoints_) {
      observations_.checkpoints.insert_or_assign(lastStep(), Checkpoint{views, {}});
    }
  }

  // The last step that was shown, step 0 before any
  StepId lastStep() const { return observations_.steps.empty() ? StepId{0} : observations_.steps.back().step; }

  const std::optional<game_boundary::Views>& latest() const { return latest_; }

 private:
  SharedScreenObservations& observations_;
  const bool checkpoints_;
  std::optional<game_boundary::Views> latest_;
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

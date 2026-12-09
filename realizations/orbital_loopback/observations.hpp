#pragma once

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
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
 * @brief A submission or a transmission record of an order
 */
using OrderRecord = std::variant<OrderSubmitted, OrderTransmitted>;

/**
 * @brief The submission records among records, in their order
 */
std::vector<OrderSubmitted> submissionRecordsOf(const std::vector<OrderRecord>& records);

/**
 * @brief The transmission records among records, in their order
 */
std::vector<OrderTransmitted> transmissionRecordsOf(const std::vector<OrderRecord>& records);

/**
 * @brief The player whose order the record is of
 */
PlayerId playerOf(const OrderRecord& record);

/**
 * @brief A view of a player's selection that the player's side was shown
 */
struct ShownSelectionView {
  game_boundary::SelectionView view;
  bool after_conclusion{false};  // Whether the side had learned the conclusion when it was shown the view
  // Steps of the devices' facts unsettled at the host's checkpoint of the view's step; none in the Domain Application,
  // where nothing is in flight
  std::vector<StepId> unsettled;
};

/**
 * @brief What one player's device reported; of the Domain Application, what it reported for that player
 */
struct DeviceObservations {
  std::vector<game_boundary::StartRejected> start_rejections;  // The player's refused starts, in order
  std::vector<game_boundary::SubmissionOutcome> outcomes;      // One per tap, in the order of the player's taps
  std::vector<OrderRecord> records;  // Submission and transmission records, in the order the side was told them
  std::vector<round_authority::RoundConcluded> conclusions;
  std::vector<ShownSelectionView> selection_views;             // Views of the player's selection, in order
  std::vector<game_boundary::HandoverProspectView> prospects;  // The player's handover prospects, in order
};

/**
 * @brief The views at the end of a step: the latest ones before the next step ran, or at the end of the run
 */
struct Checkpoint {
  game_boundary::Views views;
  std::size_t records_before{0};  // How many records the shared screen showed before these views
  // Steps of the devices' facts that had not reached the host then, and of those that had although they come from a
  // later step; none in the Domain Application, where nothing is in flight
  std::vector<StepId> unsettled;
};

/**
 * @brief A submission or transmission record the shared screen showed
 */
struct ShownRecord {
  OrderRecord record;
  StepId after_step;  // The last step shown before the record, step 0 before any
};

/**
 * @brief What a run showed at the shared screen's end
 */
struct SharedScreenObservations {
  std::vector<ShownRecord> records;  // Submission and transmission records of every player, in the order shown
  std::vector<game_boundary::StepReport> steps;
  std::vector<ArenaEvents> ended_with_round;
  std::vector<round_authority::RoundConcluded> conclusions;
  std::map<StepId, Checkpoint> checkpoints;  // By the last step that had run
};

/**
 * @brief What a run reported: at the players' end, by device, and at the shared screen's end
 */
struct Observations {
  std::map<PlayerId, DeviceObservations> devices;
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
 * @brief One player's side of a run: writes what the game reports to that player into observations, under the player
 *
 * A report is filed under the player whose side received it, whichever player it names, so a report to the wrong side
 * diverges.
 */
class ObservationsRecorder : public game_boundary::PlayersEndOutbound {
 public:
  // player: the player whose side this is
  ObservationsRecorder(Observations& observations, PlayerId player)
      : observations_{observations}, player_{std::move(player)} {}

  void startRejected(const game_boundary::StartRejected& rejected) override {
    side().start_rejections.push_back(rejected);
  }

  void submissionOutcome(const game_boundary::SubmissionOutcome& outcome) override;

  void orderSubmitted(const OrderSubmitted& submitted) override { side().records.emplace_back(submitted); }

  void orderTransmitted(const OrderTransmitted& transmitted) override { side().records.emplace_back(transmitted); }

  void concluded(const round_authority::RoundConcluded& concluded) override { side().conclusions.push_back(concluded); }

  void selectionViewUpdated(const game_boundary::SelectionView& view) override {
    side().selection_views.push_back(ShownSelectionView{view, !side().conclusions.empty(), {}});
  }

  void handoverProspectUpdated(const game_boundary::HandoverProspectView& view) override {
    side().prospects.push_back(view);
  }

 private:
  // What this player's side received so far
  DeviceObservations& side() { return observations_.devices[player_]; }

  Observations& observations_;
  const PlayerId player_;
};

/**
 * @brief One recorder per player of a run, each the side of its player
 */
std::map<PlayerId, std::unique_ptr<ObservationsRecorder>> makePlayersRecorders(Observations& observations,
                                                                               const std::vector<PlayerId>& players);

/**
 * @brief The recorders as the players' sides a game reports to
 */
game_boundary::PlayersEndOutboundByPlayer playersSidesOf(
    const std::map<PlayerId, std::unique_ptr<ObservationsRecorder>>& recorders);

/**
 * @brief The shared screen of a run: writes what the game shows into observations
 */
class SharedScreenRecorder : public game_boundary::SharedScreenEndOutbound {
 public:
  // checkpoints: whether every views report becomes the checkpoint of the last step that ran
  SharedScreenRecorder(SharedScreenObservations& observations, bool checkpoints)
      : observations_{observations}, checkpoints_{checkpoints} {}

  void orderSubmitted(const OrderSubmitted& submitted) override {
    observations_.records.push_back(ShownRecord{submitted, lastStep()});
  }

  void stepReported(const game_boundary::StepReport& step) override { observations_.steps.push_back(step); }

  void orderTransmitted(const OrderTransmitted& transmitted) override {
    observations_.records.push_back(ShownRecord{transmitted, lastStep()});
  }

  void ordersEndedWithRound(const ArenaEvents& events) override { observations_.ended_with_round.push_back(events); }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    observations_.conclusions.push_back(concluded);
  }

  void viewsUpdated(const game_boundary::Views& views) override {
    latest_ = Checkpoint{views, observations_.records.size(), {}};
    if (checkpoints_) {
      observations_.checkpoints.insert_or_assign(lastStep(), *latest_);
    }
  }

  // The last step that was shown, step 0 before any
  StepId lastStep() const { return observations_.steps.empty() ? StepId{0} : observations_.steps.back().step; }

  // The views shown last, with the records shown before them
  const std::optional<Checkpoint>& latest() const { return latest_; }

 private:
  SharedScreenObservations& observations_;
  const bool checkpoints_;
  std::optional<Checkpoint> latest_;
};

// Text form, one fact per line
std::string describe(const OrderSubmitted& submitted);
std::string describe(const OrderTransmitted& transmitted);
std::string describe(const OrderRecord& record);
std::string describe(const game_boundary::SubmissionOutcome& outcome);
std::string describe(const game_boundary::StartRejected& rejected);
std::string describe(const ActivationOutcome& outcome);
std::string describe(const ArenaEvent& event);
std::string describe(const round_authority::HandoverGranted& handover);
std::string describe(const round_authority::RoundConcluded& concluded);
std::string describe(round_authority::HandoverProspect prospect);
std::string describe(const game_boundary::SelectionView& view);
std::string describe(const game_boundary::HandoverProspectView& view);
std::string describe(const SubmissionReceipt& receipt);
std::string describe(const TransmissionReceipt& receipt);
std::string describe(const platform::phone_fact_reception_authority::LateTransmission& late);
std::string describe(const platform::phone_fact_reception_authority::SupersededTransmission& superseded);
std::string describe(const platform::phone_fact_reception_authority::DiscardedTransmission& discarded);

/**
 * @brief The observations as a readable timeline: the devices' records, the steps shown in which anything happened, the
 *        conclusion and the host's record
 */
std::vector<std::string> describeTimeline(const Observations& observations);

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

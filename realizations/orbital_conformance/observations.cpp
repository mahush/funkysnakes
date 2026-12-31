#include "orbital_conformance/observations.hpp"

#include <optional>
#include <variant>

namespace snake {
namespace orbital {
namespace conformance {

namespace reception = platform::phone_fact_reception_authority;

namespace {

std::string pointText(Point point) { return "(" + std::to_string(point.x) + "," + std::to_string(point.y) + ")"; }

std::string orderText(const PlayerId& player, OrderNumber order) { return player + " #" + std::to_string(order.value); }

std::string optionalOrderText(const std::optional<OrderNumber>& order) {
  return order ? "#" + std::to_string(order->value) : "-";
}

std::string stepText(StepId step) { return std::to_string(step.value); }

const char* directionText(Direction direction) {
  switch (direction) {
    case Direction::UP:
      return "U";
    case Direction::DOWN:
      return "D";
    case Direction::LEFT:
      return "L";
    case Direction::RIGHT:
      return "R";
  }
  return "?";
}

std::string routeText(const std::vector<Direction>& route) {
  std::string text;
  for (const Direction direction : route) {
    text += directionText(direction);
  }
  return text.empty() ? "-" : text;
}

const char* rejectionText(RejectionReason reason) {
  switch (reason) {
    case RejectionReason::SNAKE_DEAD:
      return "snake dead";
    case RejectionReason::TARGET_OFF_BOARD:
      return "target off board";
    case RejectionReason::ROUND_ENDED:
      return "round ended";
  }
  return "?";
}

const char* endText(EndReason reason) {
  switch (reason) {
    case EndReason::COMPLETED:
      return "completed";
    case EndReason::INTERRUPTED:
      return "interrupted";
    case EndReason::ELIMINATED:
      return "eliminated";
    case EndReason::ROUND_ENDED:
      return "round ended";
  }
  return "?";
}

const char* submissionRejectionText(game_boundary::SubmissionRejectionReason reason) {
  switch (reason) {
    case game_boundary::SubmissionRejectionReason::NOT_STARTED:
      return "not started";
    case game_boundary::SubmissionRejectionReason::CONCLUDED:
      return "concluded";
  }
  return "?";
}

std::string receptionText(const std::optional<reception::Rejection>& rejection) {
  if (!rejection) {
    return "received";
  }
  switch (*rejection) {
    case reception::Rejection::ROUND_NOT_STARTED:
      return "rejected, round not started";
    case reception::Rejection::ROUND_CONCLUDED:
      return "rejected, round concluded";
  }
  return "?";
}

struct OutcomeText {
  std::string operator()(const game_boundary::SubmissionAccepted& accepted) const {
    return "accepted " + orderText(accepted.player, accepted.order) + " in step " + stepText(accepted.submitted_at);
  }
  std::string operator()(const game_boundary::SubmissionRejected& rejected) const {
    return "rejected submission of " + rejected.player + ", " + submissionRejectionText(rejected.reason);
  }
};

struct ActivationText {
  std::string operator()(const OrderActivated& activated) const {
    return "activated " + orderText(activated.player, activated.order) + " interrupting " +
           optionalOrderText(activated.interrupted) + " route " + routeText(activated.route);
  }
  std::string operator()(const OrderRejected& rejected) const {
    return "rejected " + orderText(rejected.player, rejected.order) + ", " + rejectionText(rejected.reason);
  }
};

struct EventText {
  std::string operator()(const OrderEnded& ended) const {
    return "ended " + orderText(ended.player, ended.order) + ", " + endText(ended.reason) + ", interrupted by " +
           optionalOrderText(ended.interrupted_by);
  }
  std::string operator()(const FoodCollected& collected) const {
    return "food collected by " + collected.player + " at " + pointText(collected.position) + " during " +
           optionalOrderText(collected.during);
  }
  std::string operator()(const Bitten& bitten) const { return bitten.victim + " bitten by " + bitten.biter; }
  std::string operator()(const SelfBitten& bitten) const { return bitten.player + " bit itself"; }
  std::string operator()(const MutualBite& bite) const {
    return "mutual bite of " + bite.first + " and " + bite.second;
  }
};

std::string indented(const std::string& line) { return "    " + line; }

}  // namespace

std::vector<OrderSubmitted> submissionRecordsOf(const std::vector<OrderRecord>& records) {
  std::vector<OrderSubmitted> submitted;
  for (const OrderRecord& record : records) {
    if (const auto* submission = std::get_if<OrderSubmitted>(&record)) {
      submitted.push_back(*submission);
    }
  }
  return submitted;
}

std::vector<OrderTransmitted> transmissionRecordsOf(const std::vector<OrderRecord>& records) {
  std::vector<OrderTransmitted> transmitted;
  for (const OrderRecord& record : records) {
    if (const auto* transmission = std::get_if<OrderTransmitted>(&record)) {
      transmitted.push_back(*transmission);
    }
  }
  return transmitted;
}

PlayerId playerOf(const OrderRecord& record) {
  return std::visit([](const auto& order_record) { return order_record.player; }, record);
}

StepId stepOf(const OrderRecord& record) {
  if (const auto* submitted = std::get_if<OrderSubmitted>(&record)) {
    return submitted->submitted_at;
  }
  return std::get<OrderTransmitted>(record).transmitted_at;
}

Observations makeObservations(const std::vector<PlayerId>& players) {
  Observations observations;
  for (const PlayerId& player : players) {
    observations.phones[player];
  }
  return observations;
}

std::string describe(const OrderSubmitted& submitted) {
  return "submitted " + orderText(submitted.player, submitted.order) + " to " + pointText(submitted.target) +
         " in step " + stepText(submitted.submitted_at) + " replacing " + optionalOrderText(submitted.replaced) +
         " round " + std::to_string(submitted.round.value);
}

std::string describe(const OrderTransmitted& transmitted) {
  return "transmitted " + orderText(transmitted.player, transmitted.order) + " to " + pointText(transmitted.target) +
         " submitted in step " + stepText(transmitted.submitted_at) + " in step " +
         stepText(transmitted.transmitted_at) + " replacing " + optionalOrderText(transmitted.replaced) + " round " +
         std::to_string(transmitted.round.value);
}

std::string describe(const OrderRecord& record) {
  return std::visit([](const auto& order_record) { return describe(order_record); }, record);
}

std::string describe(const game_boundary::SubmissionOutcome& outcome) { return std::visit(OutcomeText{}, outcome); }

std::string describe(const ActivationOutcome& outcome) { return std::visit(ActivationText{}, outcome); }

std::string describe(const ArenaEvent& event) { return std::visit(EventText{}, event); }

std::string describe(const round_authority::HandoverGranted& handover) {
  return "handover to " + orderText(handover.player, handover.successor) + " chain " +
         std::to_string(handover.position_in_chain) + " bonus " + std::to_string(handover.bonus);
}

std::string describe(const game_boundary::StartRejected& rejected) {
  switch (rejected.reason) {
    case game_boundary::StartRejectionReason::ALREADY_STARTED:
      return "start of " + rejected.player + " rejected, already started";
  }
  return "start of " + rejected.player + " rejected";
}

std::string describe(const round_authority::RoundConcluded& concluded) {
  return "concluded round " + std::to_string(concluded.round.value) + ", " +
         (concluded.result.winner ? "winner " + *concluded.result.winner : std::string{"draw"});
}

std::string describe(round_authority::HandoverOutlook outlook) {
  switch (outlook) {
    case round_authority::HandoverOutlook::NONE:
      return "none";
    case round_authority::HandoverOutlook::CHOOSE_NOW:
      return "choose now";
    case round_authority::HandoverOutlook::SUCCESSOR_READY:
      return "successor ready";
  }
  return "?";
}

std::string describe(const game_boundary::SelectionView& view) {
  std::string selection = "no selection";
  if (view.selection) {
    selection = "selection " + orderText(view.selection->order.player, view.selection->order.id) + " of round " +
                std::to_string(view.selection->order.round.value) + " to " + pointText(view.selection->order.target) +
                " in step " + stepText(view.selection->submitted_at) + " replacing " +
                optionalOrderText(view.selection->replaced);
  }
  return "selection view of " + view.player + " after step " + stepText(view.holds_since) + ": " + selection +
         ", opportunity in step " + stepText(view.opportunity_of_submission) + ", steps of " +
         std::to_string(view.step_interval.count()) + "ms";
}

std::string describe(const game_boundary::HandoverOutlookView& view) {
  return "handover outlook of " + view.player + " from step " + stepText(view.holds_since) + ": " +
         describe(view.outlook);
}

std::string describe(const game_boundary::FoodView& view) {
  std::string food = "food view:";
  for (const auto& [id, position] : view.food) {
    food += " " + std::to_string(id.value) + "@" + pointText(position);
  }
  return food;
}

std::string describe(const placements::SubmissionReceipt& receipt) {
  return describe(receipt.submitted) + ": " + receptionText(receipt.rejection);
}

std::string describe(const placements::TransmissionReceipt& receipt) {
  std::string text = describe(receipt.transmitted) + ": " + receptionText(receipt.rejection);
  for (const round_authority::HandoverGranted& handover : receipt.handovers) {
    text += ", " + describe(handover);
  }
  return text;
}

std::string describe(const reception::LateTransmission& late) {
  return "late: " + describe(late.transmitted) + ", handed over for step " + stepText(late.step);
}

std::string describe(const reception::SupersededTransmission& superseded) {
  return "superseded: " + describe(superseded.transmitted) + ", by #" + std::to_string(superseded.by.value) +
         " in step " + stepText(superseded.step);
}

std::string describe(const reception::DiscardedTransmission& discarded) {
  return "discarded at the conclusion: " + describe(discarded.transmitted);
}

namespace {

std::vector<std::string> describePhone(std::vector<std::string> lines,
                                       const PlayerId& player,
                                       const PhoneObservations& phone) {
  lines.push_back("phone of " + player);
  for (const game_boundary::StartRejected& rejected : phone.start_rejections) {
    lines.push_back(indented(describe(rejected)));
  }
  for (const game_boundary::SubmissionOutcome& outcome : phone.outcomes) {
    lines.push_back(indented(describe(outcome)));
  }
  for (const OrderRecord& record : phone.records) {
    lines.push_back(indented(describe(record)));
  }
  for (const round_authority::RoundConcluded& concluded : phone.conclusions) {
    lines.push_back(indented(describe(concluded)));
  }
  return lines;
}

std::vector<std::string> describeStep(std::vector<std::string> lines, const game_boundary::StepReport& step) {
  if (step.activations.empty() && step.events.empty() && step.handovers.empty()) {
    return lines;
  }
  lines.push_back("  step " + stepText(step.step));
  for (const ActivationOutcome& outcome : step.activations) {
    lines.push_back(indented(describe(outcome)));
  }
  for (const ArenaEvent& event : step.events) {
    lines.push_back(indented(describe(event)));
  }
  for (const round_authority::HandoverGranted& handover : step.handovers) {
    lines.push_back(indented(describe(handover)));
  }
  return lines;
}

}  // namespace

std::vector<std::string> describeTimeline(const Observations& observations) {
  std::vector<std::string> lines;
  for (const auto& [player, phone] : observations.phones) {
    lines = describePhone(std::move(lines), player, phone);
  }
  lines.emplace_back("steps");
  for (const game_boundary::StepReport& step : observations.shared_screen.steps) {
    lines = describeStep(std::move(lines), step);
  }
  for (const ArenaEvents& events : observations.shared_screen.ended_with_round) {
    for (const ArenaEvent& event : events) {
      lines.push_back("  with the round: " + describe(event));
    }
  }
  for (const round_authority::RoundConcluded& concluded : observations.shared_screen.conclusions) {
    lines.push_back("  " + describe(concluded));
  }
  const std::map<StepId, Checkpoint>& checkpoints = observations.shared_screen.checkpoints;
  if (!checkpoints.empty()) {
    for (const auto& [player, score] : checkpoints.rbegin()->second.views.game.players) {
      lines.push_back("  banked by " + player + ": " + std::to_string(score.banked));
    }
  }
  return lines;
}

std::vector<std::string> describeHostRecord(const placements::Record& host) {
  std::vector<std::string> lines;
  lines.reserve(host.submission_receipts.size());
  for (const placements::SubmissionReceipt& receipt : host.submission_receipts) {
    lines.push_back(describe(receipt));
  }
  for (const placements::TransmissionReceipt& receipt : host.receipts) {
    lines.push_back(describe(receipt));
  }
  for (const reception::LateTransmission& late : host.late) {
    lines.push_back(describe(late));
  }
  for (const reception::SupersededTransmission& superseded : host.superseded) {
    lines.push_back(describe(superseded));
  }
  for (const reception::DiscardedTransmission& discarded : host.discarded) {
    lines.push_back(describe(discarded));
  }
  return lines;
}

void ObservationsRecorder::submissionOutcome(const game_boundary::SubmissionOutcome& outcome) {
  side().outcomes.push_back(outcome);
}

std::map<PlayerId, std::unique_ptr<ObservationsRecorder>> makePlayersRecorders(Observations& observations,
                                                                               const std::vector<PlayerId>& players) {
  std::map<PlayerId, std::unique_ptr<ObservationsRecorder>> recorders;
  for (const PlayerId& player : players) {
    recorders.emplace(player, std::make_unique<ObservationsRecorder>(observations, player));
  }
  return recorders;
}

game_boundary::PlayersEndOutboundByPlayer playersSidesOf(
    const std::map<PlayerId, std::unique_ptr<ObservationsRecorder>>& recorders) {
  game_boundary::PlayersEndOutboundByPlayer sides;
  for (const auto& [player, recorder] : recorders) {
    sides.emplace(player, *recorder);
  }
  return sides;
}

}  // namespace conformance
}  // namespace orbital
}  // namespace snake

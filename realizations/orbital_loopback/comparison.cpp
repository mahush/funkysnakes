#include "orbital_loopback/comparison.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <variant>

#include "domain/common/snake_model.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace {

namespace reception = platform::phone_fact_reception_authority;

using Lines = std::vector<std::string>;
using LinesByPlayer = std::map<PlayerId, Lines>;

// The realization's concluding step, the highest one its shared screen showed, if it concluded: from there on a
// device's facts are set aside; a step shown again or out of order does not move it
class ConcludingStep {
 public:
  explicit ConcludingStep(const SharedScreenObservations& realization) {
    if (!realization.conclusions.empty() && !realization.steps.empty()) {
      step_ = std::max_element(realization.steps.begin(),
                               realization.steps.end(),
                               [](const game_boundary::StepReport& lhs, const game_boundary::StepReport& rhs) {
                                 return lhs.step < rhs.step;
                               })
                  ->step;
    }
  }

  bool includes(StepId step) const { return step_ && step >= *step_; }

 private:
  std::optional<StepId> step_;
};

std::string pointText(Point point) { return "(" + std::to_string(point.x) + "," + std::to_string(point.y) + ")"; }

std::string joined(const Lines& lines) {
  std::string text;
  for (const std::string& line : lines) {
    text += (text.empty() ? "" : "; ") + line;
  }
  return text.empty() ? "nothing" : text;
}

// The lines followed by more lines
Lines appended(Lines lines, const Lines& more) {
  lines.insert(lines.end(), more.begin(), more.end());
  return lines;
}

// The divergences and set-aside facts of both comparisons, the first's first
Comparison combined(Comparison comparison, const Comparison& more) {
  comparison.divergences = appended(std::move(comparison.divergences), more.divergences);
  comparison.set_aside = appended(std::move(comparison.set_aside), more.set_aside);
  return comparison;
}

// Where two lists of lines differ: the first differing line, or the extra ones; nothing if they are equal
Lines compareLines(const std::string& label, const Lines& reference, const Lines& realization) {
  if (reference == realization) {
    return {};
  }
  const std::size_t common = std::min(reference.size(), realization.size());
  for (std::size_t i = 0; i < common; ++i) {
    if (reference[i] != realization[i]) {
      return {label + ", item " + std::to_string(i + 1) + ": reference `" + reference[i] + "`, realization `" +
              realization[i] + "`"};
    }
  }
  const Lines& longer = reference.size() > realization.size() ? reference : realization;
  const Lines extra{longer.begin() + static_cast<std::ptrdiff_t>(common), longer.end()};
  return {label + ": only the " + (&longer == &reference ? "reference" : "realization") + " has `" + joined(extra) +
          "`"};
}

Lines compareLinesByPlayer(const std::string& label, const LinesByPlayer& reference, const LinesByPlayer& realization) {
  std::set<PlayerId> players;
  for (const auto& [player, lines] : reference) {
    players.insert(player);
  }
  for (const auto& [player, lines] : realization) {
    players.insert(player);
  }
  Lines divergences;
  for (const PlayerId& player : players) {
    auto in_reference = reference.find(player);
    auto in_realization = realization.find(player);
    divergences = appended(std::move(divergences),
                           compareLines(label + ", " + player,
                                        in_reference == reference.end() ? Lines{} : in_reference->second,
                                        in_realization == realization.end() ? Lines{} : in_realization->second));
  }
  return divergences;
}

template <typename TItem>
Lines describedAll(const std::vector<TItem>& items) {
  Lines lines;
  for (const TItem& item : items) {
    lines.push_back(describe(item));
  }
  return lines;
}

// ----------------------------------------------------------------------------
// Steps: the items concerning each player
// ----------------------------------------------------------------------------

std::vector<PlayerId> playersConcerned(const ArenaEvent& event) {
  struct Concerned {
    std::vector<PlayerId> operator()(const OrderEnded& ended) const { return {ended.player}; }
    std::vector<PlayerId> operator()(const FoodCollected& collected) const { return {collected.player}; }
    std::vector<PlayerId> operator()(const Bitten& bitten) const { return {bitten.victim, bitten.biter}; }
    std::vector<PlayerId> operator()(const SelfBitten& bitten) const { return {bitten.player}; }
    std::vector<PlayerId> operator()(const MutualBite& bite) const { return {bite.first, bite.second}; }
  };
  return std::visit(Concerned{}, event);
}

PlayerId playerConcerned(const ActivationOutcome& outcome) {
  return std::visit([](const auto& item) { return item.player; }, outcome);
}

LinesByPlayer eventsByPlayer(const ArenaEvents& events) {
  LinesByPlayer lines;
  for (const ArenaEvent& event : events) {
    for (const PlayerId& player : playersConcerned(event)) {
      lines[player].push_back(describe(event));
    }
  }
  return lines;
}

LinesByPlayer itemsByPlayer(const game_boundary::StepReport& step) {
  LinesByPlayer lines;
  for (const ActivationOutcome& outcome : step.activations) {
    lines[playerConcerned(outcome)].push_back(describe(outcome));
  }
  for (const auto& [player, events] : eventsByPlayer(step.events)) {
    lines[player].insert(lines[player].end(), events.begin(), events.end());
  }
  for (const round_authority::HandoverGranted& handover : step.handovers) {
    lines[handover.player].push_back(describe(handover));
  }
  return lines;
}

// The shown steps' numbers, in the order they were shown
Lines stepNumbers(const SharedScreenObservations& observations) {
  Lines numbers;
  for (const game_boundary::StepReport& step : observations.steps) {
    numbers.push_back(std::to_string(step.step.value));
  }
  return numbers;
}

std::map<StepId, const game_boundary::StepReport*> stepsById(const SharedScreenObservations& observations) {
  std::map<StepId, const game_boundary::StepReport*> steps;
  for (const game_boundary::StepReport& step : observations.steps) {
    steps[step.step] = &step;
  }
  return steps;
}

Lines compareSteps(const SharedScreenObservations& reference, const SharedScreenObservations& realization) {
  const auto reference_steps = stepsById(reference);
  const auto realization_steps = stepsById(realization);
  std::set<StepId> steps;
  for (const auto& [step, report] : reference_steps) {
    steps.insert(step);
  }
  for (const auto& [step, report] : realization_steps) {
    steps.insert(step);
  }
  // Each step reported once and in order, which the reports indexed by step no longer show
  Lines divergences = compareLines("step order", stepNumbers(reference), stepNumbers(realization));
  for (StepId step : steps) {
    const std::string label = "step " + std::to_string(step.value);
    auto in_reference = reference_steps.find(step);
    auto in_realization = realization_steps.find(step);
    if (in_reference == reference_steps.end() || in_realization == realization_steps.end()) {
      divergences.push_back(label + ": ran only in the " +
                            (in_reference == reference_steps.end() ? "realization" : "reference"));
      continue;
    }
    divergences = appended(
        std::move(divergences),
        compareLinesByPlayer(label, itemsByPlayer(*in_reference->second), itemsByPlayer(*in_realization->second)));
  }
  return divergences;
}

// The orders ended with the round and the conclusions shown on the shared screen
Lines compareEndings(const SharedScreenObservations& reference, const SharedScreenObservations& realization) {
  ArenaEvents reference_ended;
  for (const ArenaEvents& events : reference.ended_with_round) {
    reference_ended.insert(reference_ended.end(), events.begin(), events.end());
  }
  ArenaEvents realization_ended;
  for (const ArenaEvents& events : realization.ended_with_round) {
    realization_ended.insert(realization_ended.end(), events.begin(), events.end());
  }
  Lines divergences =
      compareLinesByPlayer("ended with the round", eventsByPlayer(reference_ended), eventsByPlayer(realization_ended));
  return appended(
      std::move(divergences),
      compareLines("conclusion", describedAll(reference.conclusions), describedAll(realization.conclusions)));
}

// ----------------------------------------------------------------------------
// The devices' facts, and what the host made of them
// ----------------------------------------------------------------------------

bool acceptedFrom(const game_boundary::SubmissionOutcome& outcome, const ConcludingStep& concluding) {
  const auto* accepted = std::get_if<game_boundary::SubmissionAccepted>(&outcome);
  return accepted != nullptr && concluding.includes(accepted->submitted_at);
}

Comparison compareOutcomes(const PlayerId& player,
                           const DeviceObservations& reference,
                           const DeviceObservations& realization,
                           const ConcludingStep& concluding) {
  Comparison comparison;
  const std::string label = "submission outcomes, " + player;
  const std::size_t common = std::min(reference.outcomes.size(), realization.outcomes.size());
  for (std::size_t i = 0; i < common; ++i) {
    const std::string tap = label + ", tap " + std::to_string(i + 1);
    if (acceptedFrom(realization.outcomes[i], concluding)) {
      comparison.set_aside.push_back(tap + ": device " + describe(realization.outcomes[i]) + ", reference " +
                                     describe(reference.outcomes[i]));
    } else if (describe(reference.outcomes[i]) != describe(realization.outcomes[i])) {
      comparison.divergences.push_back(tap + ": reference `" + describe(reference.outcomes[i]) + "`, realization `" +
                                       describe(realization.outcomes[i]) + "`");
    }
  }
  if (reference.outcomes.size() != realization.outcomes.size()) {
    comparison.divergences.push_back(label + ": reference has " + std::to_string(reference.outcomes.size()) +
                                     ", realization " + std::to_string(realization.outcomes.size()));
  }
  return comparison;
}

std::optional<TransmissionReceipt> receiptOf(const Record& host, const OrderTransmitted& transmitted) {
  for (const TransmissionReceipt& receipt : host.receipts) {
    if (receipt.transmitted == transmitted) {
      return receipt;
    }
  }
  return std::nullopt;
}

bool discarded(const Record& host, const OrderTransmitted& transmitted) {
  return std::any_of(
      host.discarded.begin(), host.discarded.end(), [&transmitted](const reception::DiscardedTransmission& item) {
        return item.transmitted == transmitted;
      });
}

// A device's transmission from the concluding step on: set aside if it took no effect on the host
Comparison setAsideTransmission(const Record& host, const OrderTransmitted& transmitted) {
  const std::optional<TransmissionReceipt> receipt = receiptOf(host, transmitted);
  if (receipt && receipt->refusal == reception::Refusal::ROUND_CONCLUDED) {
    return Comparison{{}, {describe(*receipt)}};
  }
  if (receipt && !receipt->refusal && discarded(host, transmitted)) {
    return Comparison{{}, {describe(*receipt) + ", then discarded at the conclusion"}};
  }
  return Comparison{{"from the concluding step on, " + describe(transmitted) + ": " +
                     (receipt ? "took effect on the host" : "never reached the host")},
                    {}};
}

Comparison compareDevices(const Observations& reference,
                          const Observations& realization,
                          const ConcludingStep& concluding) {
  std::set<PlayerId> players;
  for (const auto& [player, device] : reference.devices) {
    players.insert(player);
  }
  for (const auto& [player, device] : realization.devices) {
    players.insert(player);
  }
  Comparison comparison;
  for (const PlayerId& player : players) {
    const DeviceObservations reference_device =
        reference.devices.count(player) != 0 ? reference.devices.at(player) : DeviceObservations{};
    const DeviceObservations realization_device =
        realization.devices.count(player) != 0 ? realization.devices.at(player) : DeviceObservations{};
    comparison.divergences = appended(std::move(comparison.divergences),
                                      compareLines("start refusals, " + player,
                                                   describedAll(reference_device.start_rejections),
                                                   describedAll(realization_device.start_rejections)));
    comparison =
        combined(std::move(comparison), compareOutcomes(player, reference_device, realization_device, concluding));

    Lines submitted;
    for (const OrderSubmitted& record : submissionRecordsOf(realization_device.records)) {
      if (concluding.includes(record.submitted_at)) {
        comparison.set_aside.push_back("device of " + player + ": " + describe(record));
      } else {
        submitted.push_back(describe(record));
      }
    }
    comparison.divergences = appended(
        std::move(comparison.divergences),
        compareLines(
            "submission records, " + player, describedAll(submissionRecordsOf(reference_device.records)), submitted));

    Lines transmitted;
    for (const OrderTransmitted& record : transmissionRecordsOf(realization_device.records)) {
      if (concluding.includes(record.transmitted_at)) {
        comparison = combined(std::move(comparison), setAsideTransmission(realization.host, record));
      } else {
        transmitted.push_back(describe(record));
      }
    }
    comparison.divergences = appended(std::move(comparison.divergences),
                                      compareLines("transmission records, " + player,
                                                   describedAll(transmissionRecordsOf(reference_device.records)),
                                                   transmitted));

    comparison.divergences = appended(std::move(comparison.divergences),
                                      compareLines("conclusion, " + player,
                                                   describedAll(reference_device.conclusions),
                                                   describedAll(realization_device.conclusions)));
  }
  return comparison;
}

// The submission records the host received from a player's device, in the order it received them
Lines submissionRecordsReceivedFrom(const Record& host, const PlayerId& player) {
  Lines records;
  for (const SubmissionReceipt& receipt : host.submission_receipts) {
    if (receipt.submitted.player == player) {
      records.push_back(describe(receipt.submitted));
    }
  }
  return records;
}

// The transmission records the host received from a player's device, in the order it received them
Lines transmissionRecordsReceivedFrom(const Record& host, const PlayerId& player) {
  Lines records;
  for (const TransmissionReceipt& receipt : host.receipts) {
    if (receipt.transmitted.player == player) {
      records.push_back(describe(receipt.transmitted));
    }
  }
  return records;
}

// Whether the host received every record each device made, once and in order, and none from a player without a
// device: the links deliver what is in flight before a run ends, so records from the concluding step on count too
Lines compareReceipts(const Observations& realization) {
  std::set<PlayerId> players;
  for (const auto& [player, device] : realization.devices) {
    players.insert(player);
  }
  for (const SubmissionReceipt& receipt : realization.host.submission_receipts) {
    players.insert(receipt.submitted.player);
  }
  for (const TransmissionReceipt& receipt : realization.host.receipts) {
    players.insert(receipt.transmitted.player);
  }
  Lines divergences;
  for (const PlayerId& player : players) {
    const DeviceObservations device =
        realization.devices.count(player) != 0 ? realization.devices.at(player) : DeviceObservations{};
    divergences = appended(std::move(divergences),
                           compareLines("host's receipts of submission records, " + player,
                                        describedAll(submissionRecordsOf(device.records)),
                                        submissionRecordsReceivedFrom(realization.host, player)));
    divergences = appended(std::move(divergences),
                           compareLines("host's receipts of transmission records, " + player,
                                        describedAll(transmissionRecordsOf(device.records)),
                                        transmissionRecordsReceivedFrom(realization.host, player)));
  }
  return divergences;
}

Comparison compareHostRecord(const Record& host, const ConcludingStep& concluding) {
  Comparison comparison;
  for (const SubmissionReceipt& receipt : host.submission_receipts) {
    if (receipt.refusal == reception::Refusal::ROUND_CONCLUDED) {
      comparison.set_aside.push_back("host: " + describe(receipt));
    } else if (receipt.refusal) {
      comparison.divergences.push_back("host: " + describe(receipt));
    }
  }
  for (const TransmissionReceipt& receipt : host.receipts) {
    const bool from_conclusion = concluding.includes(receipt.transmitted.transmitted_at);
    if ((receipt.refusal && !from_conclusion) || !receipt.handovers.empty()) {
      comparison.divergences.push_back("host: " + describe(receipt));
    }
  }
  for (const reception::LateTransmission& late : host.late) {
    comparison.divergences.push_back("host deviation, " + describe(late));
  }
  for (const reception::SupersededTransmission& superseded : host.superseded) {
    comparison.divergences.push_back("host deviation, " + describe(superseded));
  }
  for (const reception::DiscardedTransmission& item : host.discarded) {
    if (!concluding.includes(item.transmitted.transmitted_at)) {
      comparison.divergences.push_back("host deviation, " + describe(item));
    }
  }
  return comparison;
}

// ----------------------------------------------------------------------------
// Views at the checkpoints
// ----------------------------------------------------------------------------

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
  for (Direction direction : route) {
    text += directionText(direction);
  }
  return text.empty() ? "-" : text;
}

Lines worldLines(const game_boundary::Views& views) {
  const arena_authority::View& arena = views.arena;
  Lines lines{"step " + std::to_string(arena.step.value) + (arena.ended ? ", ended" : "") + ", board " +
              std::to_string(arena.board.width) + "x" + std::to_string(arena.board.height)};
  for (const auto& [player, snake] : arena.snakes) {
    std::string body = pointText(snake_model::head(snake));
    for (Point point : snake_model::tail(snake)) {
      body += pointText(point);
    }
    lines.push_back("snake of " + player + (snake_model::alive(snake) ? ", alive" : ", dead") + ", heading " +
                    directionText(snake_model::currentDirection(snake)) + ", " + body);
  }
  std::string food = "food";
  for (Point point : arena.food) {
    food += " " + pointText(point);
  }
  lines.push_back(food);
  for (const auto& [player, active] : arena.active) {
    lines.push_back("executing " + player + " #" + std::to_string(active.id.value) + " to " + pointText(active.target) +
                    " route " + routeText(active.remaining_route));
  }
  for (const auto& [player, step] : views.expected_completions) {
    lines.push_back("expected completion of " + player + " in step " + std::to_string(step.value));
  }
  return lines;
}

Lines roundLines(const game_boundary::Views& views) {
  Lines lines;
  for (const auto& [player, score] : views.game.players) {
    lines.push_back(player + ": banked " + std::to_string(score.banked) + ", held " + std::to_string(score.held) +
                    ", chain " + std::to_string(score.chain) + ", next handover " +
                    std::to_string(score.next_handover));
  }
  lines.push_back("remaining steps " + std::to_string(views.game.remaining_steps));
  if (views.game.result) {
    lines.push_back(views.game.result->winner ? "winner " + *views.game.result->winner : std::string{"draw"});
  }
  return lines;
}

// Waiting transmissions made up to the step, by player, each player's in the order of the view: across players their
// order carries no meaning
Lines waitingLines(const game_boundary::Views& views, StepId up_to) {
  std::vector<OrderTransmitted> waiting;
  for (const OrderTransmitted& transmitted : views.transmitted) {
    if (transmitted.transmitted_at <= up_to) {
      waiting.push_back(transmitted);
    }
  }
  std::stable_sort(waiting.begin(), waiting.end(), [](const OrderTransmitted& lhs, const OrderTransmitted& rhs) {
    return lhs.player < rhs.player;
  });
  return describedAll(waiting);
}

Lines selectionLines(const game_boundary::Views& views) {
  Lines lines;
  for (const auto& [player, selection] : views.selections.selections) {
    lines.push_back("selection of " + player + ": " + selection.order.player + " #" +
                    std::to_string(selection.order.id.value) + " of round " +
                    std::to_string(selection.order.round.value) + " to " + pointText(selection.order.target) +
                    " in step " + std::to_string(selection.submitted_at.value) +
                    (selection.replaced ? " replacing #" + std::to_string(selection.replaced->value) : ""));
  }
  for (const auto& [player, route] : views.selected_routes) {
    lines.push_back("selected route of " + player + " " + routeText(route));
  }
  for (const auto& [player, route] : views.transmitted_routes) {
    lines.push_back("transmitted route of " + player + " " + routeText(route));
  }
  for (const auto& [player, prospect] : views.handover_prospects) {
    lines.push_back("handover prospect of " + player + " " + describe(prospect));
  }
  return lines;
}

// Whether the devices' records were settled at a step, as settled() below answers
using SettledFn = std::function<bool(StepId)>;

// Whether a record counts for settling at the step: at or after the concluding step, records from it on do not
bool countsAt(StepId step, const OrderRecord& record, const ConcludingStep& concluding) {
  return !(concluding.includes(step) && concluding.includes(stepOf(record)));
}

// The records for which keep_fn holds, per player in order
template <typename TKeepFn>
std::map<PlayerId, std::vector<OrderRecord>> keptByPlayer(const std::vector<OrderRecord>& records, TKeepFn&& keep_fn) {
  std::map<PlayerId, std::vector<OrderRecord>> kept;
  for (const OrderRecord& record : records) {
    if (keep_fn(record)) {
      kept[playerOf(record)].push_back(record);
    }
  }
  return kept;
}

// The records the shared screen showed before the views of its checkpoint, in the order shown
std::vector<OrderRecord> recordsShownBefore(const SharedScreenObservations& shared_screen,
                                            const Checkpoint& checkpoint) {
  std::vector<OrderRecord> records;
  for (std::size_t i = 0; i < std::min(checkpoint.records_before, shared_screen.records.size()); ++i) {
    records.push_back(shared_screen.records[i].record);
  }
  return records;
}

// Whether the devices' records were settled at the shared screen's checkpoint of the step: before its views, the
// shared screen showed each player's records of the step or earlier, as the devices made them, and none of a later
// step; records that do not count at the step are left out. Without a checkpoint of the step, they were not settled.
bool settled(StepId step, const Observations& realization, const ConcludingStep& concluding) {
  auto checkpoint = realization.shared_screen.checkpoints.find(step);
  if (checkpoint == realization.shared_screen.checkpoints.end()) {
    return false;
  }
  std::vector<OrderRecord> made;
  for (const auto& [player, device] : realization.devices) {
    made.insert(made.end(), device.records.begin(), device.records.end());
  }
  auto made_by_player = keptByPlayer(made, [step, &concluding](const OrderRecord& record) {
    return stepOf(record) <= step && countsAt(step, record, concluding);
  });
  auto shown_by_player =
      keptByPlayer(recordsShownBefore(realization.shared_screen, checkpoint->second),
                   [step, &concluding](const OrderRecord& record) { return countsAt(step, record, concluding); });
  return made_by_player == shown_by_player;
}

Lines compareCheckpoints(const SharedScreenObservations& reference,
                         const SharedScreenObservations& realization,
                         const SettledFn& settled_fn) {
  std::set<StepId> steps;
  for (const auto& [step, checkpoint] : reference.checkpoints) {
    steps.insert(step);
  }
  for (const auto& [step, checkpoint] : realization.checkpoints) {
    steps.insert(step);
  }
  Lines divergences;
  for (StepId step : steps) {
    const std::string label = "checkpoint " + std::to_string(step.value);
    auto in_reference = reference.checkpoints.find(step);
    auto in_realization = realization.checkpoints.find(step);
    if (in_reference == reference.checkpoints.end() || in_realization == realization.checkpoints.end()) {
      divergences.push_back(label + ": only in the " +
                            (in_reference == reference.checkpoints.end() ? "realization" : "reference"));
      continue;
    }
    const game_boundary::Views& expected = in_reference->second.views;
    const game_boundary::Views& actual = in_realization->second.views;
    divergences =
        appended(std::move(divergences), compareLines(label + ", world", worldLines(expected), worldLines(actual)));
    divergences =
        appended(std::move(divergences), compareLines(label + ", round", roundLines(expected), roundLines(actual)));
    divergences = appended(std::move(divergences),
                           compareLines(label + ", waiting", waitingLines(expected, step), waitingLines(actual, step)));
    if (settled_fn(step)) {
      divergences = appended(std::move(divergences),
                             compareLines(label + ", selections", selectionLines(expected), selectionLines(actual)));
    }
  }
  return divergences;
}

// ----------------------------------------------------------------------------
// Players' views
// ----------------------------------------------------------------------------

// The players with a device in either run
std::set<PlayerId> playersWithDevice(const Observations& reference, const Observations& realization) {
  std::set<PlayerId> players;
  for (const Observations* observations : {&reference, &realization}) {
    for (const auto& [player, device] : observations->devices) {
      players.insert(player);
    }
  }
  return players;
}

// What a player's device reported in a run; nothing for a player without a device there
const DeviceObservations& deviceOf(const Observations& observations, const PlayerId& player) {
  static const DeviceObservations NO_DEVICE;
  auto device = observations.devices.find(player);
  return device != observations.devices.end() ? device->second : NO_DEVICE;
}

// The parts of a view of a player's selection that do not depend on the devices' facts
Lines selectionViewTimingLines(const game_boundary::SelectionView& view) {
  return {"player " + view.player + ", step " + std::to_string(view.step.value) + ", opportunity in step " +
          std::to_string(view.opportunity_of_submission.value) + ", steps of " +
          std::to_string(view.step_interval.count()) + "ms"};
}

// The part of a view of a player's selection that depends on the devices' facts: the selection
Lines selectionViewSelectionLines(const game_boundary::SelectionView& view) {
  Lines lines;
  if (view.selection) {
    lines.push_back(
        "selection " + view.selection->order.player + " #" + std::to_string(view.selection->order.id.value) +
        " of round " + std::to_string(view.selection->order.round.value) + " to " +
        pointText(view.selection->order.target) + " in step " + std::to_string(view.selection->submitted_at.value) +
        (view.selection->replaced ? " replacing #" + std::to_string(view.selection->replaced->value) : ""));
  }
  return lines;
}

// The views of a player's selection shown before the concluding step and, if the side's conclusion counts, before it
std::vector<ShownSelectionView> selectionViewsBefore(const ConcludingStep& concluding,
                                                     bool until_side_concluded,
                                                     const std::vector<ShownSelectionView>& views) {
  std::vector<ShownSelectionView> before;
  for (const ShownSelectionView& shown : views) {
    if (!concluding.includes(shown.view.step) && !(until_side_concluded && shown.after_conclusion)) {
      before.push_back(shown);
    }
  }
  return before;
}

// A player's views of the selection before the concluding step, one to one in order: as many in both runs, the step,
// the opportunity and the step interval equal, the selection only where the devices' facts were settled. Of the
// realization, the views a device showed after it learned the conclusion are set aside as well.
Lines compareSelectionViews(const PlayerId& player,
                            const DeviceObservations& reference,
                            const DeviceObservations& realization,
                            const ConcludingStep& concluding,
                            const SettledFn& settled_fn) {
  const std::vector<ShownSelectionView> expected = selectionViewsBefore(concluding, false, reference.selection_views);
  const std::vector<ShownSelectionView> shown = selectionViewsBefore(concluding, true, realization.selection_views);
  Lines divergences = compareLines(
      "selection views of " + player + ", count", {std::to_string(expected.size())}, {std::to_string(shown.size())});
  for (std::size_t i = 0; i < std::min(expected.size(), shown.size()); ++i) {
    const std::string label = "selection view of " + player + ", number " + std::to_string(i + 1);
    divergences = appended(
        std::move(divergences),
        compareLines(label, selectionViewTimingLines(expected[i].view), selectionViewTimingLines(shown[i].view)));
    if (settled_fn(shown[i].view.step)) {
      divergences = appended(std::move(divergences),
                             compareLines(label + ", selection",
                                          selectionViewSelectionLines(expected[i].view),
                                          selectionViewSelectionLines(shown[i].view)));
    }
  }
  return divergences;
}

// The handover prospect view a player was shown last of those from a step or earlier, if any
std::optional<game_boundary::HandoverProspectView> prospectHoldingAt(
    StepId step, const std::vector<game_boundary::HandoverProspectView>& prospects) {
  std::optional<game_boundary::HandoverProspectView> holding;
  for (const game_boundary::HandoverProspectView& view : prospects) {
    if (view.step <= step) {
      holding = view;
    }
  }
  return holding;
}

// The handover prospect a player was shown to hold at the end of each step either run told one from, before the
// concluding step, where the devices' facts were settled at the shared screen's checkpoint of the step
Lines compareProspects(const PlayerId& player,
                       const DeviceObservations& reference,
                       const DeviceObservations& realization,
                       const ConcludingStep& concluding,
                       const SettledFn& settled_fn) {
  std::set<StepId> steps;
  for (const auto* prospects : {&reference.prospects, &realization.prospects}) {
    for (const game_boundary::HandoverProspectView& view : *prospects) {
      steps.insert(view.step);
    }
  }
  Lines divergences;
  for (StepId step : steps) {
    if (concluding.includes(step) || !settled_fn(step)) {
      continue;
    }
    // The player the view names and its prospect; the step it holds from may differ while facts are in flight
    auto prospect_text_fn = [](const std::optional<game_boundary::HandoverProspectView>& view) {
      return Lines{view ? "of " + view->player + ": " + describe(view->prospect) : std::string{"no prospect"}};
    };
    divergences = appended(std::move(divergences),
                           compareLines("handover prospect of " + player + " at step " + std::to_string(step.value),
                                        prospect_text_fn(prospectHoldingAt(step, reference.prospects)),
                                        prospect_text_fn(prospectHoldingAt(step, realization.prospects))));
  }
  return divergences;
}

// ----------------------------------------------------------------------------
// The shared screen's end
// ----------------------------------------------------------------------------

// Every line with a prefix naming where it was observed
Lines prefixed(const std::string& prefix, Lines lines) {
  for (std::string& line : lines) {
    line = prefix + line;
  }
  return lines;
}

// The records of the player's orders the shared screen showed, in the order shown
std::vector<OrderRecord> shownRecordsOf(const SharedScreenObservations& observations, const PlayerId& player) {
  std::vector<OrderRecord> records;
  for (const ShownRecord& shown : observations.records) {
    if (playerOf(shown.record) == player) {
      records.push_back(shown.record);
    }
  }
  return records;
}

bool refusedAsConcluded(const Record& host, const OrderSubmitted& submitted) {
  return std::any_of(
      host.submission_receipts.begin(), host.submission_receipts.end(), [&submitted](const SubmissionReceipt& receipt) {
        return receipt.submitted == submitted && receipt.refusal == reception::Refusal::ROUND_CONCLUDED;
      });
}

// A player's records on both shared screens: the realization's from the concluding step on, and the reference's the
// host refused as concluded and so never showed, are set aside
Comparison compareSharedScreenRecords(const PlayerId& player,
                                      const SharedScreenObservations& reference,
                                      const SharedScreenObservations& realization,
                                      const Record& host,
                                      const ConcludingStep& concluding) {
  Comparison comparison;
  Lines reference_submitted;
  for (const OrderSubmitted& record : submissionRecordsOf(shownRecordsOf(reference, player))) {
    if (refusedAsConcluded(host, record)) {
      comparison.set_aside.push_back("shared screen, never shown: " + describe(record));
    } else {
      reference_submitted.push_back(describe(record));
    }
  }
  Lines submitted;
  for (const OrderSubmitted& record : submissionRecordsOf(shownRecordsOf(realization, player))) {
    if (concluding.includes(record.submitted_at)) {
      comparison.set_aside.push_back("shared screen: " + describe(record));
    } else {
      submitted.push_back(describe(record));
    }
  }
  comparison.divergences =
      appended(std::move(comparison.divergences),
               compareLines("shared screen, submission records, " + player, reference_submitted, submitted));

  Lines transmitted;
  for (const OrderTransmitted& record : transmissionRecordsOf(shownRecordsOf(realization, player))) {
    if (concluding.includes(record.transmitted_at)) {
      comparison.set_aside.push_back("shared screen: " + describe(record));
    } else {
      transmitted.push_back(describe(record));
    }
  }
  comparison.divergences = appended(std::move(comparison.divergences),
                                    compareLines("shared screen, transmission records, " + player,
                                                 describedAll(transmissionRecordsOf(shownRecordsOf(reference, player))),
                                                 transmitted));
  return comparison;
}

Comparison compareSharedScreen(const Observations& reference,
                               const Observations& realization,
                               const ConcludingStep& concluding,
                               const SettledFn& settled_fn) {
  std::set<PlayerId> players;
  for (const SharedScreenObservations* observations : {&reference.shared_screen, &realization.shared_screen}) {
    for (const ShownRecord& shown : observations->records) {
      players.insert(playerOf(shown.record));
    }
  }
  Comparison comparison;
  for (const PlayerId& player : players) {
    comparison =
        combined(std::move(comparison),
                 compareSharedScreenRecords(
                     player, reference.shared_screen, realization.shared_screen, realization.host, concluding));
  }
  comparison.divergences =
      appended(std::move(comparison.divergences),
               prefixed("shared screen, ", compareSteps(reference.shared_screen, realization.shared_screen)));
  comparison.divergences =
      appended(std::move(comparison.divergences),
               prefixed("shared screen, ", compareEndings(reference.shared_screen, realization.shared_screen)));
  comparison.divergences = appended(
      std::move(comparison.divergences),
      prefixed("shared screen, ", compareCheckpoints(reference.shared_screen, realization.shared_screen, settled_fn)));
  return comparison;
}

}  // namespace

bool settled(StepId step, const Observations& realization) {
  return settled(step, realization, ConcludingStep{realization.shared_screen});
}

Comparison compare(const Observations& reference, const Observations& realization) {
  const ConcludingStep concluding{realization.shared_screen};
  const SettledFn settled_fn = [&realization, &concluding](StepId step) {
    return settled(step, realization, concluding);
  };
  Comparison comparison = compareDevices(reference, realization, concluding);
  for (const PlayerId& player : playersWithDevice(reference, realization)) {
    const DeviceObservations& expected = deviceOf(reference, player);
    const DeviceObservations& shown = deviceOf(realization, player);
    comparison.divergences = appended(std::move(comparison.divergences),
                                      compareSelectionViews(player, expected, shown, concluding, settled_fn));
    comparison.divergences =
        appended(std::move(comparison.divergences), compareProspects(player, expected, shown, concluding, settled_fn));
  }
  comparison = combined(std::move(comparison), compareHostRecord(realization.host, concluding));
  comparison.divergences = appended(std::move(comparison.divergences), compareReceipts(realization));
  comparison = combined(std::move(comparison), compareSharedScreen(reference, realization, concluding, settled_fn));
  return comparison;
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

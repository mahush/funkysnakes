#include "orbital_conformance/comparison.hpp"

#include <algorithm>
#include <cstddef>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <variant>

#include "domain/common/snake_authority.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"

namespace snake {
namespace orbital {
namespace conformance {

namespace {

using Lines = std::vector<std::string>;
using LinesByPlayer = std::map<PlayerId, Lines>;

// The realization's concluding step, the highest one its shared screen showed, if it concluded: from there on a
// phone's facts are set aside; a step shown again or out of order does not move it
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
      return {
          label + ", item " + std::to_string(i + 1) + ": reference `" + reference[i] + "`, realization `" +
              realization[i] + "`",
      };
    }
  }
  const Lines& longer = reference.size() > realization.size() ? reference : realization;
  const Lines extra{longer.begin() + static_cast<std::ptrdiff_t>(common), longer.end()};
  return {
      label + ": only the " + (&longer == &reference ? "reference" : "realization") + " has `" + joined(extra) + "`",
  };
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
    const auto in_reference = reference.find(player);
    const auto in_realization = realization.find(player);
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
  for (const StepId step : steps) {
    const std::string label = "step " + std::to_string(step.value);
    const auto in_reference = reference_steps.find(step);
    const auto in_realization = realization_steps.find(step);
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
// The phones' facts
// ----------------------------------------------------------------------------

bool acceptedFrom(const game_boundary::SubmissionOutcome& outcome, const ConcludingStep& concluding) {
  const auto* accepted = std::get_if<game_boundary::SubmissionAccepted>(&outcome);
  return accepted != nullptr && concluding.includes(accepted->submitted_at);
}

Comparison compareOutcomes(const PlayerId& player,
                           const PhoneObservations& reference,
                           const PhoneObservations& realization,
                           const ConcludingStep& concluding) {
  Comparison comparison;
  const std::string label = "submission outcomes, " + player;
  const std::size_t common = std::min(reference.outcomes.size(), realization.outcomes.size());
  for (std::size_t i = 0; i < common; ++i) {
    const std::string tap = label + ", tap " + std::to_string(i + 1);
    if (acceptedFrom(realization.outcomes[i], concluding)) {
      comparison.set_aside.push_back(tap + ": phone " + describe(realization.outcomes[i]) + ", reference " +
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

Comparison comparePhones(const Observations& reference,
                         const Observations& realization,
                         const ConcludingStep& concluding) {
  std::set<PlayerId> players;
  for (const auto& [player, phone] : reference.phones) {
    players.insert(player);
  }
  for (const auto& [player, phone] : realization.phones) {
    players.insert(player);
  }
  Comparison comparison;
  for (const PlayerId& player : players) {
    const PhoneObservations reference_phone =
        reference.phones.count(player) != 0 ? reference.phones.at(player) : PhoneObservations{};
    const PhoneObservations realization_phone =
        realization.phones.count(player) != 0 ? realization.phones.at(player) : PhoneObservations{};
    comparison.divergences = appended(std::move(comparison.divergences),
                                      compareLines("start rejections, " + player,
                                                   describedAll(reference_phone.start_rejections),
                                                   describedAll(realization_phone.start_rejections)));
    comparison =
        combined(std::move(comparison), compareOutcomes(player, reference_phone, realization_phone, concluding));

    Lines records;
    for (const OrderRecord& record : realization_phone.records) {
      if (concluding.includes(stepOf(record))) {
        comparison.set_aside.push_back("phone of " + player + ": " + describe(record));
      } else {
        records.push_back(describe(record));
      }
    }
    comparison.divergences =
        appended(std::move(comparison.divergences),
                 compareLines("records, " + player, describedAll(reference_phone.records), records));

    comparison.divergences = appended(std::move(comparison.divergences),
                                      compareLines("conclusion, " + player,
                                                   describedAll(reference_phone.conclusions),
                                                   describedAll(realization_phone.conclusions)));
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
  for (const Direction direction : route) {
    text += directionText(direction);
  }
  return text.empty() ? "-" : text;
}

Lines worldLines(const game_boundary::Views& views) {
  const arena_authority::View& arena = views.arena;
  Lines lines{
      "step " + std::to_string(arena.step.value) + (arena.ended ? ", ended" : "") + ", board " +
          std::to_string(arena.board.width) + "x" + std::to_string(arena.board.height),
  };
  for (const auto& [player, snake] : arena.snakes) {
    std::string body = pointText(snake_authority::head(snake));
    for (const Point point : snake_authority::tail(snake)) {
      body += pointText(point);
    }
    lines.push_back("snake of " + player + (snake_authority::alive(snake) ? ", alive" : ", dead") + ", heading " +
                    directionText(snake_authority::currentDirection(snake)) + ", " + body);
  }
  std::string food = "food";
  for (const arena_authority::Food& item : arena.food) {
    food += " " + (item.id ? std::to_string(item.id->value) : std::string{"-"}) + "@" + pointText(item.position);
  }
  lines.push_back(food);
  for (const auto& [player, order] : arena.executing) {
    lines.push_back("executing " + player + " #" + std::to_string(order.id.value) + " to " + pointText(order.target) +
                    " route " + routeText(order.remaining_route));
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
                    ", chain " + std::to_string(score.chain_length) + ", next handover " +
                    std::to_string(score.next_handover_bonus));
  }
  lines.push_back("steps to time limit " + std::to_string(views.game.steps_to_time_limit));
  if (views.game.result) {
    lines.push_back(views.game.result->winner ? "winner " + *views.game.result->winner : std::string{"draw"});
  }
  return lines;
}

// Waiting transmissions made up to the step, by player, each player's in the order of the view: across players their
// order carries no meaning
Lines waitingLines(const game_boundary::Views& views, StepId up_to) {
  std::vector<OrderTransmitted> waiting;
  for (const OrderTransmitted& transmitted : views.transmitted_waiting) {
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
  for (const auto& [player, outlook] : views.handover_outlooks) {
    lines.push_back("handover outlook of " + player + " " + describe(outlook));
  }
  return lines;
}

// Whether the phones' records were settled at a step, as settled() below answers
using SettledFn = std::function<bool(StepId)>;

// The records a run's phones made, per player whose order they are of, each in the order made
std::map<PlayerId, std::vector<OrderRecord>> recordsMadeIn(const Observations& run) {
  std::map<PlayerId, std::vector<OrderRecord>> made;
  for (const auto& [player, phone] : run.phones) {
    for (const OrderRecord& record : phone.records) {
      made[playerOf(record)].push_back(record);
    }
  }
  return made;
}

// Whether, per player, the first count shown records are, in order, exactly that player's made records that
// keep_made_fn keeps; one walk over the shown records, with a cursor into each player's made ones
template <typename TKeepMadeFn>
bool showedExactlyPerPlayer(const std::vector<ShownRecord>& shown,
                            std::size_t count,
                            const std::map<PlayerId, std::vector<OrderRecord>>& made,
                            TKeepMadeFn&& keep_made_fn) {
  std::map<PlayerId, std::size_t> matched;  // Per player, how many of the made records the walk has passed
  for (std::size_t i = 0; i < std::min(count, shown.size()); ++i) {
    const OrderRecord& record = shown[i].record;
    const auto of_player = made.find(playerOf(record));
    if (of_player == made.end()) {
      return false;
    }
    const std::vector<OrderRecord>& records = of_player->second;
    std::size_t& next = matched[of_player->first];
    while (next < records.size() && !keep_made_fn(records[next])) {
      ++next;
    }
    if (next == records.size() || !(records[next] == record)) {
      return false;
    }
    ++next;
  }
  for (const auto& [player, records] : made) {
    const auto at = matched.find(player);
    const std::size_t from = at != matched.end() ? at->second : 0;
    if (std::any_of(records.begin() + static_cast<std::ptrdiff_t>(from), records.end(), keep_made_fn)) {
      return false;
    }
  }
  return true;
}

// Whether the phones' records were settled at the shared screen's checkpoint of the step: before its views, the
// shared screen showed each player's records of the step or earlier, as the phones made them, and none of a later
// step. From the concluding step on they are settled, as the conclusion fixes which records took effect. Without a
// checkpoint of the step, they were not settled.
bool settled(StepId step,
             const std::map<PlayerId, std::vector<OrderRecord>>& made,
             const SharedScreenObservations& shared_screen,
             const ConcludingStep& concluding) {
  const auto checkpoint = shared_screen.checkpoints.find(step);
  if (checkpoint == shared_screen.checkpoints.end()) {
    return false;
  }
  if (concluding.includes(step)) {
    return true;
  }
  const auto made_by_step_fn = [step](const OrderRecord& record) { return stepOf(record) <= step; };
  return showedExactlyPerPlayer(shared_screen.records, checkpoint->second.records_before, made, made_by_step_fn);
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
  for (const StepId step : steps) {
    const std::string label = "checkpoint " + std::to_string(step.value);
    const auto in_reference = reference.checkpoints.find(step);
    const auto in_realization = realization.checkpoints.find(step);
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

// The players with a phone in either run
std::set<PlayerId> playersWithPhone(const Observations& reference, const Observations& realization) {
  std::set<PlayerId> players;
  for (const Observations* observations : {&reference, &realization}) {
    for (const auto& [player, phone] : observations->phones) {
      players.insert(player);
    }
  }
  return players;
}

// What a player's phone reported in a run; nothing for a player without a phone there
const PhoneObservations& phoneOf(const Observations& observations, const PlayerId& player) {
  static const PhoneObservations NO_PHONE;
  const auto phone = observations.phones.find(player);
  return phone != observations.phones.end() ? phone->second : NO_PHONE;
}

// The parts of a view of a player's selection that do not depend on the phones' facts
Lines selectionViewTimingLines(const game_boundary::SelectionView& view) {
  return {
      "player " + view.player + ", step " + std::to_string(view.holds_since.value) + ", opportunity in step " +
          std::to_string(view.opportunity_of_submission.value) + ", steps of " +
          std::to_string(view.step_interval.count()) + "ms",
  };
}

// The part of a view of a player's selection that depends on the phones' facts: the selection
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
    if (!concluding.includes(shown.view.holds_since) && !(until_side_concluded && shown.after_conclusion)) {
      before.push_back(shown);
    }
  }
  return before;
}

// A player's views of the selection before the concluding step, one to one in order: as many in both runs, the step,
// the opportunity and the step interval equal, the selection only where the phones' facts were settled. Of the
// realization, the views a phone showed after it learned the conclusion are set aside as well.
Lines compareSelectionViews(const PlayerId& player,
                            const PhoneObservations& reference,
                            const PhoneObservations& realization,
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
    if (settled_fn(shown[i].view.holds_since)) {
      divergences = appended(std::move(divergences),
                             compareLines(label + ", selection",
                                          selectionViewSelectionLines(expected[i].view),
                                          selectionViewSelectionLines(shown[i].view)));
    }
  }
  return divergences;
}

// A player's food views, one to one in order: as many in both runs, each equal
Lines compareFoodViews(const PlayerId& player,
                       const PhoneObservations& reference,
                       const PhoneObservations& realization) {
  Lines divergences = compareLines("food views of " + player + ", count",
                                   {std::to_string(reference.food_views.size())},
                                   {std::to_string(realization.food_views.size())});
  for (std::size_t i = 0; i < std::min(reference.food_views.size(), realization.food_views.size()); ++i) {
    divergences = appended(std::move(divergences),
                           compareLines("food view of " + player + ", number " + std::to_string(i + 1),
                                        {describe(reference.food_views[i])},
                                        {describe(realization.food_views[i])}));
  }
  return divergences;
}

// The handover outlook view a player was shown last of those from a step or earlier, if any
std::optional<game_boundary::HandoverOutlookView> outlookHoldingAt(
    StepId step, const std::vector<game_boundary::HandoverOutlookView>& outlooks) {
  std::optional<game_boundary::HandoverOutlookView> holding;
  for (const game_boundary::HandoverOutlookView& view : outlooks) {
    if (view.holds_since <= step) {
      holding = view;
    }
  }
  return holding;
}

// The handover outlook a player was shown to hold at the end of each step either run told one from, before the
// concluding step, where the phones' facts were settled at the shared screen's checkpoint of the step
Lines compareOutlooks(const PlayerId& player,
                      const PhoneObservations& reference,
                      const PhoneObservations& realization,
                      const ConcludingStep& concluding,
                      const SettledFn& settled_fn) {
  std::set<StepId> steps;
  for (const auto* outlooks : {&reference.outlooks, &realization.outlooks}) {
    for (const game_boundary::HandoverOutlookView& view : *outlooks) {
      steps.insert(view.holds_since);
    }
  }
  Lines divergences;
  for (const StepId step : steps) {
    if (concluding.includes(step) || !settled_fn(step)) {
      continue;
    }
    // The player the view names and its outlook; the step it holds from may differ while facts are in flight
    const auto outlook_text_fn = [](const std::optional<game_boundary::HandoverOutlookView>& view) {
      return Lines{view ? "of " + view->player + ": " + describe(view->outlook) : std::string{"no outlook"}};
    };
    divergences = appended(std::move(divergences),
                           compareLines("handover outlook of " + player + " at step " + std::to_string(step.value),
                                        outlook_text_fn(outlookHoldingAt(step, reference.outlooks)),
                                        outlook_text_fn(outlookHoldingAt(step, realization.outlooks))));
  }
  return divergences;
}

// ----------------------------------------------------------------------------
// The shared screen's end
// ----------------------------------------------------------------------------

// Every line with a prefix naming where it was observed
Lines prefixed(const std::string& prefix, Lines lines) {
  for (std::string& line : lines) {
    line.insert(0, prefix);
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

// The records of a phone its run's shared screen never showed, in the phone's order: those after the last record it
// showed, cut off by the conclusion, and those before it, skipped
struct UnshownRecords {
  std::vector<OrderRecord> cut_off;
  std::vector<OrderRecord> skipped;
};

UnshownRecords unshownRecordsOf(const std::vector<OrderRecord>& made, std::vector<OrderRecord> shown) {
  UnshownRecords unshown;
  for (const OrderRecord& record : made) {
    const auto found = std::find(shown.begin(), shown.end(), record);
    if (found != shown.end()) {
      shown.erase(found);
      unshown.skipped.insert(unshown.skipped.end(), unshown.cut_off.begin(), unshown.cut_off.end());
      unshown.cut_off.clear();
    } else {
      unshown.cut_off.push_back(record);
    }
  }
  return unshown;
}

// The step a transmission record's order is scheduled to take part in (Transmission Schedule Policy)
StepId scheduledStepOf(const OrderRecord& record) {
  return transmission_schedule_policy::scheduledStepOf(std::get<OrderTransmitted>(record).transmitted_at);
}

// Whether a record the shared screen never showed may have been cut off by the conclusion. A transmission record from
// the concluding step on has no step left to take part in. Under the Timing Assumption a record arrives within the
// transmission window of being made, which is one step interval, so a submission record of a step s arrives before step
// s + 2 runs: only one of the step before the concluding one or later may arrive after the conclusion.
bool mayBeCutOff(const OrderRecord& record, const ConcludingStep& concluding) {
  if (std::holds_alternative<OrderSubmitted>(record)) {
    return concluding.includes(StepId{stepOf(record).value + 1});
  }
  return concluding.includes(stepOf(record));
}

// A player's records on both shared screens: the realization's from the concluding step on are set aside if the
// player's phone made them, and so are the reference's counterparts of the records the player's phone made last and
// the realization's shared screen never showed, as far as the conclusion may have cut them off; a record never shown
// before a shown one was skipped
Comparison compareSharedScreenRecords(const PlayerId& player,
                                      const SharedScreenObservations& reference,
                                      const SharedScreenObservations& realization,
                                      const PhoneObservations& phone,
                                      const ConcludingStep& concluding) {
  Comparison comparison;
  const UnshownRecords unshown = unshownRecordsOf(phone.records, shownRecordsOf(realization, player));
  for (const OrderRecord& record : unshown.skipped) {
    comparison.divergences.push_back("shared screen, never shown before a later record of " + player + ": " +
                                     describe(record));
  }
  for (const OrderRecord& record : unshown.cut_off) {
    if (mayBeCutOff(record, concluding)) {
      continue;
    }
    if (std::holds_alternative<OrderSubmitted>(record)) {
      comparison.divergences.push_back("shared screen, never shown and not cut off by the conclusion: " +
                                       describe(record));
    } else {
      comparison.divergences.push_back("shared screen, never shown by its step " +
                                       std::to_string(scheduledStepOf(record).value) + ": " + describe(record));
    }
  }
  for (const ShownRecord& shown : realization.records) {
    if (playerOf(shown.record) == player && std::holds_alternative<OrderTransmitted>(shown.record) &&
        shown.after_step >= scheduledStepOf(shown.record)) {
      comparison.divergences.push_back("shared screen, shown after its step " +
                                       std::to_string(scheduledStepOf(shown.record).value) + ": " +
                                       describe(shown.record));
    }
  }
  const auto cut_off_fn = [&unshown, &concluding](const OrderRecord& record) {
    return mayBeCutOff(record, concluding) &&
           std::find(unshown.cut_off.begin(), unshown.cut_off.end(), record) != unshown.cut_off.end();
  };
  Lines reference_records;
  for (const OrderRecord& record : shownRecordsOf(reference, player)) {
    if (cut_off_fn(record)) {
      comparison.set_aside.push_back("shared screen, never shown: " + describe(record));
    } else {
      reference_records.push_back(describe(record));
    }
  }
  Lines records;
  for (const OrderRecord& record : shownRecordsOf(realization, player)) {
    const bool made_by_phone = std::find(phone.records.begin(), phone.records.end(), record) != phone.records.end();
    if (concluding.includes(stepOf(record)) && made_by_phone) {
      comparison.set_aside.push_back("shared screen: " + describe(record));
    } else {
      records.push_back(describe(record));
    }
  }
  comparison.divergences = appended(std::move(comparison.divergences),
                                    compareLines("shared screen, records, " + player, reference_records, records));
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
    comparison = combined(
        std::move(comparison),
        compareSharedScreenRecords(
            player, reference.shared_screen, realization.shared_screen, phoneOf(realization, player), concluding));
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
  return settled(
      step, recordsMadeIn(realization), realization.shared_screen, ConcludingStep{realization.shared_screen});
}

Comparison compare(const Observations& reference, const Observations& realization) {
  const ConcludingStep concluding{realization.shared_screen};
  const std::map<PlayerId, std::vector<OrderRecord>> made = recordsMadeIn(realization);
  const SettledFn settled_fn = [&made, &realization, &concluding](StepId step) {
    return settled(step, made, realization.shared_screen, concluding);
  };
  Comparison comparison = comparePhones(reference, realization, concluding);
  for (const PlayerId& player : playersWithPhone(reference, realization)) {
    const PhoneObservations& expected = phoneOf(reference, player);
    const PhoneObservations& shown = phoneOf(realization, player);
    comparison.divergences = appended(std::move(comparison.divergences),
                                      compareSelectionViews(player, expected, shown, concluding, settled_fn));
    comparison.divergences =
        appended(std::move(comparison.divergences), compareOutlooks(player, expected, shown, concluding, settled_fn));
    comparison.divergences = appended(std::move(comparison.divergences), compareFoodViews(player, expected, shown));
  }
  comparison = combined(std::move(comparison), compareSharedScreen(reference, realization, concluding, settled_fn));
  return comparison;
}

}  // namespace conformance
}  // namespace orbital
}  // namespace snake

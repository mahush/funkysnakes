#include "domain/orbital/orbital_game_domain_application.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <variant>
#include <vector>

#include "domain/orbital/admission_policy.hpp"
#include "domain/orbital/board_setup_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "orbital_game_domain_application_mechanics.hpp"
#include "snake/container_utils.hpp"

namespace snake {
namespace orbital {
namespace orbital_game_domain_application {

namespace {

using admission_policy::GamePhase;
using game_boundary::FoodView;
using game_boundary::StartRejected;
using game_boundary::StepReport;
using game_boundary::SubmissionAccepted;
using game_boundary::SubmissionRejected;
using game_boundary::Views;
using mechanics::appendObservations;
using mechanics::Observations;
using mechanics::StepObservations;

bool isStarted(const State& state) { return state.game.has_value(); }

// Phase of the game, read from whether one started and from the Round Authority
GamePhase phaseOf(const State& state) {
  if (!isStarted(state)) {
    return GamePhase::NOT_STARTED;
  }
  return round_authority::isRunning(*state.game) ? GamePhase::RUNNING : GamePhase::CONCLUDED;
}

// Route an order to each player's target would get from the snake's current position
std::map<PlayerId, std::vector<Direction>> routesTo(const arena_authority::State& arena,
                                                    const std::map<PlayerId, Point>& targets) {
  std::map<PlayerId, std::vector<Direction>> routes;
  for (const auto& [player, target] : targets) {
    if (auto route = arena_authority::routeIfActivatedNow(arena, player, target)) {
      routes[player] = std::move(*route);
    }
  }
  return routes;
}

// Split the transmitted orders into those taking part in the step, as the Transmission Schedule Policy answers, and
// those waiting for a later step
std::tuple<std::vector<Order>, std::vector<OrderTransmitted>> ordersTakingPart(
    std::vector<OrderTransmitted> transmitted, StepId step) {
  std::vector<Order> taking_part;
  std::vector<OrderTransmitted> waiting;
  for (OrderTransmitted& sent : transmitted) {
    if (transmission_schedule_policy::takesPartIn(sent.transmitted_at, step)) {
      taking_part.push_back(mechanics::orderOf(sent));
    } else {
      waiting.push_back(std::move(sent));
    }
  }
  return {std::move(taking_part), std::move(waiting)};
}

// Step in which each executing order is expected to complete, as the Arena Authority expects it
std::map<PlayerId, StepId> expectedCompletions(const arena_authority::State& arena) {
  std::map<PlayerId, StepId> completions;
  for (const PlayerId& player : arena_authority::alivePlayers(arena)) {
    if (std::optional<StepId> completion = arena_authority::expectedCompletionStep(arena, player)) {
      completions[player] = *completion;
    }
  }
  return completions;
}

// What choosing a successor would earn each player now, as the Round Authority decides it from the player's
// executing order (Arena Authority), selection (Order Selection Authority) and transmitted orders
std::map<PlayerId, round_authority::HandoverOutlook> handoverOutlooks(const State& state,
                                                                      const std::set<PlayerId>& players,
                                                                      const order_selection_authority::View& selections,
                                                                      const std::map<PlayerId, StepId>& completions) {
  std::map<PlayerId, round_authority::HandoverOutlook> outlooks;
  for (const PlayerId& player : players) {
    round_authority::OutlookContext context{
        arena_authority::lastCompletedStep(*state.arena),
        std::nullopt,
        std::nullopt,
        false,
        false,
    };
    if (const auto completion = completions.find(player); completion != completions.end()) {
      context.expected_completion = completion->second;
    }
    if (const auto selection = selections.selections.find(player); selection != selections.selections.end()) {
      context.selection_submitted_at = selection->second.submitted_at;
      context.selection_replaced_another = selection->second.replaced.has_value();
    }
    context.transmitted_order_waiting = std::any_of(
        state.transmitted_waiting.begin(), state.transmitted_waiting.end(), [&player](const OrderTransmitted& sent) {
          return sent.player == player;
        });
    outlooks[player] = round_authority::handoverOutlook(*state.game, player, context);
  }
  return outlooks;
}

// The players of the game (Round Authority)
std::set<PlayerId> playersOf(const round_authority::State& game) {
  std::set<PlayerId> players;
  for (const auto& [player, score] : round_authority::view(game).players) {
    players.insert(player);
  }
  return players;
}

// The view of each player's selection (Order Selection Authority): the last step (Arena Authority) and the opportunity
// that sends a selection made after it (Transmission Schedule Policy)
std::vector<game_boundary::SelectionView> selectionViewsOf(const State& state,
                                                           const std::set<PlayerId>& players,
                                                           const order_selection_authority::View& selections) {
  const StepId step = arena_authority::lastCompletedStep(*state.arena);
  std::vector<game_boundary::SelectionView> views;
  for (const PlayerId& player : players) {
    std::optional<order_selection_authority::Selection> selection;
    if (const auto selected = selections.selections.find(player); selected != selections.selections.end()) {
      selection = selected->second;
    }
    views.push_back(game_boundary::SelectionView{
        player,
        std::move(selection),
        step,
        transmission_schedule_policy::opportunityOfSubmission(step),
        pacing_policy::STEP_INTERVAL,
    });
  }
  return views;
}

std::tuple<State, Observations> withViews(State state, Observations observations) {
  if (isStarted(state)) {
    const std::set<PlayerId> players = playersOf(*state.game);
    order_selection_authority::View selections = order_selection_authority::view(*state.selections);
    std::map<PlayerId, std::vector<Direction>> selected_routes =
        routesTo(*state.arena, mechanics::selectedTargets(selections));
    std::map<PlayerId, std::vector<Direction>> transmitted_routes =
        routesTo(*state.arena, mechanics::transmittedTargets(state.transmitted_waiting));
    std::map<PlayerId, StepId> completions = expectedCompletions(*state.arena);
    std::map<PlayerId, round_authority::HandoverOutlook> outlooks =
        handoverOutlooks(state, arena_authority::alivePlayers(*state.arena), selections, completions);
    std::vector<game_boundary::SelectionView> views = selectionViewsOf(state, players, selections);
    observations.selection_views.insert(observations.selection_views.end(), views.begin(), views.end());
    const StepId step = arena_authority::lastCompletedStep(*state.arena);
    for (const auto& [player, outlook] : handoverOutlooks(state, players, selections, completions)) {
      observations.outlook_views.push_back(game_boundary::HandoverOutlookView{player, step, outlook});
    }
    observations.food_views.push_back(FoodView{arena_authority::identifiedFood(*state.arena)});
    observations.views = Views{
        arena_authority::view(*state.arena),
        std::move(selections),
        state.transmitted_waiting,
        round_authority::view(*state.game),
        pacing_policy::STEP_INTERVAL,
        pacing_policy::LAST_STEP,
        transmission_schedule_policy::opportunitiesOfRound(),
        std::move(completions),
        std::move(selected_routes),
        std::move(transmitted_routes),
        std::move(outlooks),
    };
  }
  return {std::move(state), std::move(observations)};
}

std::vector<PlayerId> playersOf(const arena_authority::RoundSetup& setup) {
  std::vector<PlayerId> players;
  players.reserve(setup.layout.snakes.size());
  for (const auto& [player, snake] : setup.layout.snakes) {
    players.push_back(player);
  }
  return players;
}

// Carry out the Round Authority's conclusion intent: end execution, then cancel the selections
std::tuple<State, Observations> conclude(State state, const round_authority::RoundConcluded& concluded) {
  auto [arena, end_events] = arena_authority::endRound(std::move(*state.arena));
  state.arena = std::move(arena);
  state.selections = order_selection_authority::cancel(std::move(*state.selections));

  Observations observations;
  observations.end_of_round_events = std::move(end_events);
  observations.concluded = concluded;
  return {std::move(state), std::move(observations)};
}

std::tuple<State, std::vector<OrderTransmitted>, std::vector<round_authority::HandoverGranted>> transmitSelections(
    State state, StepId opportunity) {
  auto [selections, transmissions] = order_selection_authority::transmit(std::move(*state.selections), opportunity);
  state.selections = std::move(selections);
  state.transmitted_waiting.insert(state.transmitted_waiting.end(), transmissions.begin(), transmissions.end());

  std::vector<round_authority::HandoverGranted> handovers;
  for (const OrderTransmitted& transmitted : transmissions) {
    auto [game, granted] = round_authority::observeTransmission(std::move(*state.game), transmitted);
    state.game = std::move(game);
    handovers.insert(handovers.end(), granted.begin(), granted.end());
  }
  return {std::move(state), std::move(transmissions), std::move(handovers)};
}

// One arena step, with every Authority observing its complete outcome before the next step
std::tuple<State, Observations> runStep(const RandomIntGeneratorFn& random_int_fn, State state) {
  state.clock.next_step += pacing_policy::STEP_INTERVAL;

  const StepId step = arena_authority::upcomingStep(*state.arena);
  auto [taking_part, waiting] = ordersTakingPart(std::move(state.transmitted_waiting), step);
  state.transmitted_waiting = std::move(waiting);
  auto [arena, activations, events] = arena_authority::tick(random_int_fn, std::move(*state.arena), taking_part);
  state.arena = std::move(arena);
  auto [game, handovers, concluded] = round_authority::observeStep(
      std::move(*state.game), step, activations, events, arena_authority::alivePlayers(*state.arena));
  state.game = std::move(game);

  Observations observations;
  observations.steps.push_back(
      StepObservations{StepReport{step, std::move(activations), std::move(events), std::move(handovers)}, {}});
  observations.food_views.push_back(FoodView{arena_authority::identifiedFood(*state.arena)});
  if (concluded) {
    auto [concluded_state, conclusion] = conclude(std::move(state), *concluded);
    return {std::move(concluded_state), appendObservations(std::move(observations), std::move(conclusion))};
  }
  if (transmission_schedule_policy::isOpportunity(step)) {
    auto [transmitted_state, transmissions, revealed_handovers] = transmitSelections(std::move(state), step);
    state = std::move(transmitted_state);
    StepObservations& reported = observations.steps.back();
    reported.report.handovers.insert(
        reported.report.handovers.end(), revealed_handovers.begin(), revealed_handovers.end());
    reported.transmitted = std::move(transmissions);
  }
  observations.selection_views =
      selectionViewsOf(state, playersOf(*state.game), order_selection_authority::view(*state.selections));
  return {std::move(state), std::move(observations)};
}

// Begin the game with a given world, as far as the Admission Policy admits a start
std::tuple<State, Observations> startGame(const RandomIntGeneratorFn& random_int_fn,
                                          State state,
                                          const PlayerId& player,
                                          const arena_authority::RoundSetup& setup) {
  if (std::optional<game_boundary::StartRejectionReason> reason = admission_policy::startRejectionIn(phaseOf(state))) {
    Observations observations;
    observations.start_rejected = StartRejected{player, *reason};
    return withViews(std::move(state), std::move(observations));
  }

  state.arena = arena_authority::startRound(random_int_fn, setup);
  state.selections = order_selection_authority::startRound(setup.round);
  state.transmitted_waiting.clear();
  state.game = round_authority::startRound(setup.round, playersOf(setup));
  state.clock = VirtualClock{};
  return withViews(std::move(state), {});
}

std::tuple<State, Observations> apply(const RandomIntGeneratorFn& random_int_fn, State state, const Start& start) {
  return startGame(random_int_fn,
                   std::move(state),
                   start.player,
                   arena_authority::RoundSetup{start.round, board_setup_policy::startLayout(), {}});
}

std::tuple<State, Observations> apply(State state, const Submit& submit) {
  Observations observations;
  if (std::optional<game_boundary::SubmissionRejectionReason> reason =
          admission_policy::submissionRejectionIn(phaseOf(state))) {
    observations.submission = SubmissionRejected{submit.player, *reason};
    return withViews(std::move(state), std::move(observations));
  }

  auto [selections, submitted] = order_selection_authority::submit(
      std::move(*state.selections),
      order_selection_authority::Submission{submit.player, submit.target, pacing_policy::stepAt(state.clock.now)});
  state.selections = std::move(selections);
  observations.submission = SubmissionAccepted{submitted.player, submitted.order, submitted.submitted_at};
  observations.submitted = submitted;
  return withViews(std::move(state), std::move(observations));
}

// Elapsed time is not negative here; DomainApplication::elapse refuses negative time
std::tuple<State, Observations> apply(const RandomIntGeneratorFn& random_int_fn,
                                      State state,
                                      const TimeElapsed& elapsed) {
  Observations observations;
  if (!isStarted(state)) {
    return {std::move(state), std::move(observations)};
  }

  const std::chrono::milliseconds until = state.clock.now + elapsed.duration;
  while (round_authority::isRunning(*state.game) && state.clock.next_step <= until) {
    state.clock.now = state.clock.next_step;
    auto [next, step_observations] = runStep(random_int_fn, std::move(state));
    state = std::move(next);
    observations = appendObservations(std::move(observations), std::move(step_observations));
  }
  if (round_authority::isRunning(*state.game)) {
    state.clock.now = until;
  }

  return withViews(std::move(state), std::move(observations));
}

// The transition each kind of input takes
std::tuple<State, Observations> takeEffect(const RandomIntGeneratorFn& random_int_fn, State state, const Start& start) {
  return apply(random_int_fn, std::move(state), start);
}

std::tuple<State, Observations> takeEffect(const RandomIntGeneratorFn& /* random_int_fn */,
                                           State state,
                                           const Submit& submit) {
  return apply(std::move(state), submit);
}

std::tuple<State, Observations> takeEffect(const RandomIntGeneratorFn& random_int_fn,
                                           State state,
                                           const TimeElapsed& elapsed) {
  return apply(random_int_fn, std::move(state), elapsed);
}

std::tuple<State, Observations> takeEffect(const RandomIntGeneratorFn& random_int_fn,
                                           State state,
                                           const PlayerId& player,
                                           const arena_authority::RoundSetup& setup) {
  return startGame(random_int_fn, std::move(state), player, setup);
}

}  // namespace

DomainApplication::DomainApplication(game_boundary::PlayersEndOutboundByPlayer players,
                                     game_boundary::SharedScreenEndOutbound& shared_screen,
                                     RandomIntGeneratorFn random_int_fn)
    : ExecutionInterface{std::move(random_int_fn)}, players_{std::move(players)}, shared_screen_{shared_screen} {
  requireSidesOfExactlyPlayersOf(board_setup_policy::startLayout());
}

void DomainApplication::requireSidesOfExactlyPlayersOf(const StartLayout& layout) const {
  for (const auto& [player, snake] : layout.snakes) {
    if (players_.count(player) == 0) {
      throw std::invalid_argument{"every player of the game needs a side"};
    }
  }
  for (const auto& [player, side] : players_) {
    if (layout.snakes.count(player) == 0) {
      throw std::invalid_argument{"a side is for a player of the game"};
    }
  }
}

void DomainApplication::reportChangedSelectionViews(const std::vector<game_boundary::SelectionView>& views) {
  for (const game_boundary::SelectionView& view : views) {
    const auto last = reported_selection_views_.find(view.player);
    if (last == reported_selection_views_.end() || !(last->second.selection == view.selection) ||
        last->second.opportunity_of_submission != view.opportunity_of_submission) {
      players_.at(view.player).get().selectionViewUpdated(view);
      reported_selection_views_.insert_or_assign(view.player, view);  // Only once its report returned
    }
  }
}

void DomainApplication::reportChangedOutlooks(const std::vector<game_boundary::HandoverOutlookView>& views) {
  for (const game_boundary::HandoverOutlookView& view : views) {
    const auto last = reported_outlooks_.find(view.player);
    if (last == reported_outlooks_.end() || last->second != view.outlook) {
      players_.at(view.player).get().handoverOutlookUpdated(view);
      reported_outlooks_[view.player] = view.outlook;  // Only once its report returned
    }
  }
}

void DomainApplication::reportChangedFoodViews(const std::vector<FoodView>& views) {
  for (const FoodView& view : views) {
    for (const auto& [player, side] : players_) {
      if (!(containers::valueAt(reported_food_views_, player) == view)) {
        side.get().foodViewUpdated(view);
        reported_food_views_.insert_or_assign(player, view);  // Only once its report returned
      }
    }
  }
}

void DomainApplication::requireSideOf(const PlayerId& player) const {
  if (players_.count(player) == 0) {
    throw std::invalid_argument{"a player without a side is no player of the game"};
  }
}

void DomainApplication::start(const Start& start) {
  requireSideOf(start.player);
  take(start);
}

void DomainApplication::submit(const Submit& submit) {
  requireSideOf(submit.player);
  take(submit);
}

void DomainApplication::elapse(const TimeElapsed& elapsed) {
  if (elapsed.duration < std::chrono::milliseconds{0}) {
    throw std::invalid_argument{"elapsed time must not be negative"};
  }
  take(elapsed);
}

void DomainApplication::take(Input input) {
  waiting_.push_back(std::move(input));
  if (reporting_) {
    return;  // A callback of the report under way called; the input waits for its turn
  }

  reporting_ = true;
  try {
    while (!waiting_.empty()) {
      const Input next = std::move(waiting_.front());
      waiting_.pop_front();
      // The transition gets a copy, so an owner that throws leaves the game as it was
      auto [state, observations] = std::visit(
          [this](const auto& item) {
            if constexpr (std::is_same_v<std::decay_t<decltype(item)>, StartWithSetup>) {
              return takeEffect(randomIntFn(), state_, item.player, item.setup);
            } else {
              return takeEffect(randomIntFn(), state_, item);
            }
          },
          next);
      state_ = std::move(state);
      mechanics::deliver(observations, players_);
      reportChangedSelectionViews(observations.selection_views);
      reportChangedOutlooks(observations.outlook_views);
      reportChangedFoodViews(observations.food_views);
      mechanics::deliver(observations, shared_screen_);
    }
  } catch (...) {
    waiting_.clear();
    reporting_ = false;
    throw;
  }
  reporting_ = false;
}

}  // namespace orbital_game_domain_application
}  // namespace orbital
}  // namespace snake

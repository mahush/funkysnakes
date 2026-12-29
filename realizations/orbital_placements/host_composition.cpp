#include "orbital_placements/host_composition.hpp"

#include <iterator>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

#include "domain/orbital/admission_policy.hpp"
#include "domain/orbital/board_setup_policy.hpp"
#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "snake/container_utils.hpp"

namespace snake {
namespace orbital {
namespace placements {

namespace {

namespace reception = platform::phone_fact_reception_authority;
using admission_policy::GamePhase;
using State = HostComposition::State;

// Everything one input caused, in order of occurrence
struct Observations {
  std::optional<game_boundary::StartRejected> start_rejected;
  std::optional<OrderSubmitted> submitted;      // A forwarded submission record, once received
  std::optional<OrderTransmitted> transmitted;  // A forwarded transmission record, once received
  std::vector<game_boundary::StepReport> steps;
  ArenaEvents end_of_round_events;  // Orders ended because the round concluded
  std::optional<round_authority::RoundConcluded> concluded;
  std::optional<game_boundary::Views> views;           // Views after the input, once started
  std::optional<placement_link::GameStarted> started;  // For the phones, after the report
  // Each player's handover outlook from the last step on, once started
  std::map<PlayerId, game_boundary::HandoverOutlookView> outlooks;
  // The food view after every step that ran and after the input, once started, oldest first
  std::vector<game_boundary::FoodView> food_views;
};

template <typename TItem>
std::vector<TItem> appended(std::vector<TItem> list, std::vector<TItem> items) {
  list.insert(list.end(), std::make_move_iterator(items.begin()), std::make_move_iterator(items.end()));
  return list;
}

// Phase of the game, read from whether one started and from the Round Authority
GamePhase phaseOf(const State& state) {
  if (!state.game) {
    return GamePhase::NOT_STARTED;
  }
  return round_authority::isRunning(*state.game) ? GamePhase::RUNNING : GamePhase::CONCLUDED;
}

// ----------------------------------------------------------------------------
// Views, built from the host's own owners
// ----------------------------------------------------------------------------

// Each player's target, of several transmissions of a player the latest
std::map<PlayerId, Point> targetsOf(const std::vector<OrderTransmitted>& transmitted) {
  std::map<PlayerId, Point> targets;
  for (const OrderTransmitted& sent : transmitted) {
    targets[sent.player] = sent.target;
  }
  return targets;
}

std::map<PlayerId, Point> targetsOf(const order_selection_authority::View& selections) {
  std::map<PlayerId, Point> targets;
  for (const auto& [player, selection] : selections.selections) {
    targets[player] = selection.order.target;
  }
  return targets;
}

// Route each target would get from the player's snake now, as the Arena Authority answers
std::map<PlayerId, std::vector<Direction>> routesNowTo(const arena_authority::State& arena,
                                                       const std::map<PlayerId, Point>& targets) {
  std::map<PlayerId, std::vector<Direction>> routes;
  for (const auto& [player, target] : targets) {
    if (std::optional<std::vector<Direction>> route = arena_authority::routeIfActivatedNow(arena, player, target)) {
      routes[player] = std::move(*route);
    }
  }
  return routes;
}

// Step each executing order is expected to complete in, as the Arena Authority expects it
std::map<PlayerId, StepId> completionsOf(const arena_authority::State& arena) {
  std::map<PlayerId, StepId> completions;
  for (const PlayerId& player : arena_authority::alivePlayers(arena)) {
    if (std::optional<StepId> completion = arena_authority::expectedCompletionStep(arena, player)) {
      completions[player] = *completion;
    }
  }
  return completions;
}

// What choosing a successor would earn each player now, as the Round Authority answers from the executing order
// (Arena Authority), the shown selection and the waiting transmissions (Phone Fact Reception Authority)
std::map<PlayerId, round_authority::HandoverOutlook> outlooksOf(const State& state,
                                                                const std::set<PlayerId>& players,
                                                                const std::map<PlayerId, StepId>& completions,
                                                                const std::vector<OrderTransmitted>& waiting) {
  std::map<PlayerId, round_authority::HandoverOutlook> outlooks;
  for (const PlayerId& player : players) {
    round_authority::OutlookContext context{
        arena_authority::lastCompletedStep(*state.arena), std::nullopt, std::nullopt, false, false};
    if (const auto completion = completions.find(player); completion != completions.end()) {
      context.expected_completion = completion->second;
    }
    if (const auto selection = state.selections.selections.find(player);
        selection != state.selections.selections.end()) {
      context.selected_at = selection->second.submitted_at;
      context.selection_replaced = selection->second.replaced.has_value();
    }
    for (const OrderTransmitted& sent : waiting) {
      context.transmission_pending = context.transmission_pending || sent.player == player;
    }
    outlooks[player] = round_authority::handoverOutlook(*state.game, player, context);
  }
  return outlooks;
}

Observations withViews(Observations observations, const State& state) {
  if (!state.game) {
    return observations;
  }
  std::vector<OrderTransmitted> waiting = reception::waiting(state.reception);
  std::map<PlayerId, StepId> completions = completionsOf(*state.arena);
  std::map<PlayerId, round_authority::HandoverOutlook> outlooks =
      outlooksOf(state, arena_authority::alivePlayers(*state.arena), completions, waiting);
  std::set<PlayerId> players;
  for (const auto& [player, score] : round_authority::view(*state.game).players) {
    players.insert(player);
  }
  const StepId step = arena_authority::lastCompletedStep(*state.arena);
  for (const auto& [player, outlook] : outlooksOf(state, players, completions, waiting)) {
    observations.outlooks[player] = game_boundary::HandoverOutlookView{player, step, outlook};
  }
  observations.food_views.push_back(game_boundary::FoodView{arena_authority::identifiedFood(*state.arena)});
  std::map<PlayerId, std::vector<Direction>> selected_routes = routesNowTo(*state.arena, targetsOf(state.selections));
  std::map<PlayerId, std::vector<Direction>> transmitted_routes = routesNowTo(*state.arena, targetsOf(waiting));
  observations.views = game_boundary::Views{arena_authority::view(*state.arena),
                                            state.selections,
                                            std::move(waiting),
                                            round_authority::view(*state.game),
                                            pacing_policy::STEP_INTERVAL,
                                            pacing_policy::LAST_STEP,
                                            transmission_schedule_policy::opportunitiesOfRound(),
                                            std::move(completions),
                                            std::move(selected_routes),
                                            std::move(transmitted_routes),
                                            std::move(outlooks)};
  return observations;
}

// ----------------------------------------------------------------------------
// Inputs
// ----------------------------------------------------------------------------

std::vector<PlayerId> playersOf(const arena_authority::RoundSetup& setup) {
  std::vector<PlayerId> players;
  players.reserve(setup.layout.snakes.size());
  for (const auto& [player, snake] : setup.layout.snakes) {
    players.push_back(player);
  }
  return players;
}

// Begin the game, as far as the Admission Policy admits a start
std::tuple<State, Observations> started(const RandomIntGeneratorFn& random_int_fn,
                                        State state,
                                        const game_boundary::Start& start,
                                        std::chrono::milliseconds t0) {
  Observations observations;
  if (std::optional<game_boundary::StartRejectionReason> reason = admission_policy::startRejectionIn(phaseOf(state))) {
    observations.start_rejected = game_boundary::StartRejected{start.player, *reason};
    observations = withViews(std::move(observations), state);
    return {std::move(state), std::move(observations)};
  }

  const arena_authority::RoundSetup setup{start.round, board_setup_policy::startLayout(), {}};
  state.arena = arena_authority::startRound(random_int_fn, setup);
  state.game = round_authority::startRound(setup.round, playersOf(setup));
  state.reception = reception::startRound(std::move(state.reception));
  state.selections = order_selection_authority::View{};
  state.t0 = t0;
  observations.started = placement_link::GameStarted{start.round, t0, std::nullopt, {}};
  observations = withViews(std::move(observations), state);
  return {std::move(state), std::move(observations)};
}

// Carry out the Round Authority's conclusion intent: end execution, stop showing selections, discard what still waits
std::tuple<State, Observations> concludedWith(State state,
                                              Observations observations,
                                              const round_authority::RoundConcluded& concluded) {
  auto [arena, end_events] = arena_authority::endRound(std::move(*state.arena));
  state.arena = std::move(arena);
  state.selections = order_selection_authority::View{};
  auto [reception_state, discarded] = reception::conclude(std::move(state.reception));
  state.reception = std::move(reception_state);
  state.record.discarded = appended(std::move(state.record.discarded), std::move(discarded));

  observations.end_of_round_events = std::move(end_events);
  observations.concluded = concluded;
  return {std::move(state), std::move(observations)};
}

// One arena step of a running game, with every Authority observing its complete outcome
std::tuple<State, Observations> stepped(const RandomIntGeneratorFn& random_int_fn,
                                        State state,
                                        Observations observations) {
  const StepId step = arena_authority::upcomingStep(*state.arena);
  auto [reception_state, orders, late, superseded] = reception::takeOrdersForStep(std::move(state.reception), step);
  state.reception = std::move(reception_state);
  state.record.late = appended(std::move(state.record.late), std::move(late));
  state.record.superseded = appended(std::move(state.record.superseded), std::move(superseded));
  auto [arena, activations, events] = arena_authority::tick(random_int_fn, std::move(*state.arena), orders);
  state.arena = std::move(arena);
  auto [game, handovers, concluded] = round_authority::observeStep(
      std::move(*state.game), step, activations, events, arena_authority::alivePlayers(*state.arena));
  state.game = std::move(game);

  observations.steps.push_back(
      game_boundary::StepReport{step, std::move(activations), std::move(events), std::move(handovers)});
  observations.food_views.push_back(game_boundary::FoodView{arena_authority::identifiedFood(*state.arena)});
  if (concluded) {
    std::tie(state, observations) = concludedWith(std::move(state), std::move(observations), *concluded);
  }
  // NOLINTNEXTLINE(bugprone-use-after-move): std::tie gave it a new value
  return {std::move(state), std::move(observations)};
}

// Run every step whose time (Pacing Policy, from t0) the host time has reached, while the game is running
std::tuple<State, Observations> ranDueSteps(const RandomIntGeneratorFn& random_int_fn,
                                            State state,
                                            std::chrono::milliseconds host_time) {
  Observations observations;
  // NOLINTNEXTLINE(bugprone-use-after-move): std::tie gave it a new value
  while (phaseOf(state) == GamePhase::RUNNING &&
         state.t0 + pacing_policy::timeOfStep(arena_authority::upcomingStep(*state.arena)) <= host_time) {
    // NOLINTNEXTLINE(bugprone-use-after-move): std::tie gave it a new value
    std::tie(state, observations) = stepped(random_int_fn, std::move(state), std::move(observations));
  }
  observations = withViews(std::move(observations), state);
  return {std::move(state), std::move(observations)};
}

// Show the forwarded selection, as far as the Phone Fact Reception Authority receives it
std::tuple<State, Observations> selected(State state, const OrderSubmitted& submitted) {
  const std::optional<reception::Rejection> rejection = reception::receive(state.reception, submitted);
  state.record.submission_receipts.push_back(SubmissionReceipt{submitted, rejection});
  if (!rejection) {
    state.selections.selections[submitted.player] = order_selection_authority::Selection{
        Order{submitted.round, submitted.order, submitted.player, submitted.target},
        submitted.submitted_at,
        submitted.replaced};
  }
  Observations observations;
  if (!rejection) {
    observations.submitted = submitted;
  }
  observations = withViews(std::move(observations), state);
  return {std::move(state), std::move(observations)};
}

// Receive the forwarded transmission; once received, it ends showing the player's selection and is learned
std::tuple<State, Observations> received(State state, const OrderTransmitted& transmitted) {
  auto [reception_state, rejection] = reception::receive(std::move(state.reception), transmitted);
  state.reception = std::move(reception_state);
  std::vector<round_authority::HandoverGranted> handovers;
  if (!rejection) {
    state.selections.selections.erase(transmitted.player);
    std::tie(state.game, handovers) = round_authority::observeTransmission(std::move(*state.game), transmitted);
  }
  state.record.receipts.push_back(TransmissionReceipt{transmitted, rejection, std::move(handovers)});
  Observations observations;
  if (!rejection) {
    observations.transmitted = transmitted;
  }
  observations = withViews(std::move(observations), state);
  return {std::move(state), std::move(observations)};
}

// Tell each phone its player's handover outlook, once the game started, if it differs from what the phone was told
// last, the start telling the first; return what each phone was told last
std::map<PlayerId, round_authority::HandoverOutlook> toldOutlooks(
    const Observations& observations,
    const placement_link::HostToPhoneByPlayer& phones,
    std::map<PlayerId, round_authority::HandoverOutlook> told) {
  for (const auto& [player, phone] : phones) {
    const auto view = observations.outlooks.find(player);
    if (view == observations.outlooks.end()) {
      continue;
    }
    if (observations.started) {
      told[player] = view->second.outlook;  // Told with the start
      continue;
    }
    const auto last = told.find(player);
    if (last == told.end() || last->second != view->second.outlook) {
      phone.get().handoverOutlookUpdated(view->second);
      told[player] = view->second.outlook;
    }
  }
  return told;
}

// Tell each phone every food view, once the game started, that differs from what the phone was told last, the start
// telling the first; return what each phone was told last
std::map<PlayerId, game_boundary::FoodView> toldFoodViews(const Observations& observations,
                                                          const placement_link::HostToPhoneByPlayer& phones,
                                                          std::map<PlayerId, game_boundary::FoodView> told) {
  if (observations.food_views.empty()) {
    return told;
  }
  for (const auto& [player, phone] : phones) {
    if (observations.started) {
      told[player] = observations.food_views.back();  // Told with the start
      continue;
    }
    for (const game_boundary::FoodView& view : observations.food_views) {
      if (!(containers::valueAt(told, player) == view)) {
        phone.get().foodViewUpdated(view);
        told[player] = view;
      }
    }
  }
  return told;
}

void deliver(const Observations& observations,
             game_boundary::SharedScreenEndOutbound& shared_screen,
             const placement_link::HostToPhoneByPlayer& phones) {
  if (observations.submitted) {
    shared_screen.orderSubmitted(*observations.submitted);
  }
  if (observations.transmitted) {
    shared_screen.orderTransmitted(*observations.transmitted);
  }
  for (const game_boundary::StepReport& step : observations.steps) {
    shared_screen.stepReported(step);
  }
  if (!observations.end_of_round_events.empty()) {
    shared_screen.ordersEndedWithRound(observations.end_of_round_events);
  }
  if (observations.concluded) {
    shared_screen.concluded(*observations.concluded);
  }
  if (observations.views) {
    shared_screen.viewsUpdated(*observations.views);
  }
  if (observations.start_rejected) {
    phones.at(observations.start_rejected->player).get().startRejected(*observations.start_rejected);
  }
  for (const auto& [player, phone] : phones) {
    if (observations.started) {
      placement_link::GameStarted started = *observations.started;
      if (const auto outlook = observations.outlooks.find(player); outlook != observations.outlooks.end()) {
        started.outlook = outlook->second;
      }
      started.food_view = observations.food_views.back();
      phone.get().gameStarted(started);
    }
    if (observations.concluded) {
      phone.get().concluded(*observations.concluded);
    }
  }
}

}  // namespace

HostComposition::HostComposition(game_boundary::SharedScreenEndOutbound& shared_screen,
                                 placement_link::HostToPhoneByPlayer phones,
                                 RandomIntGeneratorFn random_int_fn)
    : shared_screen_{shared_screen}, phones_{std::move(phones)}, random_int_fn_{std::move(random_int_fn)} {
  if (!random_int_fn_) {
    throw std::invalid_argument{"a random number source is required"};
  }
}

void HostComposition::start(const game_boundary::Start& start, std::chrono::milliseconds t0) {
  take(StartAt{start, t0});
}

void HostComposition::runDueSteps(std::chrono::milliseconds host_time) { take(DueStepsAt{host_time}); }

void HostComposition::forward(const OrderSubmitted& submitted) { take(submitted); }

void HostComposition::forward(const OrderTransmitted& transmitted) { take(transmitted); }

const Record& HostComposition::record() const { return state_.record; }

void HostComposition::take(Input input) {
  waiting_.push_back(std::move(input));
  if (reporting_) {
    return;  // A callback of the report under way called; the input waits for its turn
  }

  reporting_ = true;
  while (!waiting_.empty()) {
    const Input next = std::move(waiting_.front());
    waiting_.pop_front();
    auto [state, observations] = std::visit(
        [this](const auto& item) {
          using TInput = std::decay_t<decltype(item)>;
          if constexpr (std::is_same_v<TInput, StartAt>) {
            return started(random_int_fn_, std::move(state_), item.start, item.t0);
          } else if constexpr (std::is_same_v<TInput, DueStepsAt>) {
            return ranDueSteps(random_int_fn_, std::move(state_), item.host_time);
          } else if constexpr (std::is_same_v<TInput, OrderSubmitted>) {
            return selected(std::move(state_), item);
          } else {
            return received(std::move(state_), item);
          }
        },
        next);
    state_ = std::move(state);
    deliver(observations, shared_screen_, phones_);
    told_outlooks_ = toldOutlooks(observations, phones_, std::move(told_outlooks_));
    told_food_views_ = toldFoodViews(observations, phones_, std::move(told_food_views_));
  }
  reporting_ = false;
}

}  // namespace placements
}  // namespace orbital
}  // namespace snake

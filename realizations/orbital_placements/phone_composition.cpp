#include "orbital_placements/phone_composition.hpp"

#include <algorithm>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"

namespace snake {
namespace orbital {
namespace placements {

using admission_policy::GamePhase;

PhoneComposition::PhoneComposition(PlayerId player,
                                   game_boundary::PlayersEndOutbound& players,
                                   placement_link::PhoneToHost& host)
    : player_{std::move(player)}, players_{players}, host_{host} {}

void PhoneComposition::gameStarted(const placement_link::GameStarted& started) { take(started); }

void PhoneComposition::start(const game_boundary::Start& start) { take(start); }

void PhoneComposition::startRejected(const game_boundary::StartRejected& rejected) { take(rejected); }

void PhoneComposition::handoverProspectUpdated(const game_boundary::HandoverProspectView& view) { take(view); }

void PhoneComposition::foodViewUpdated(const game_boundary::FoodView& view) { take(view); }

void PhoneComposition::concluded(const round_authority::RoundConcluded& concluded) { take(concluded); }

void PhoneComposition::transmitAtDueOpportunities(std::chrono::milliseconds host_time) {
  take(DueOpportunitiesAt{host_time});
}

void PhoneComposition::submit(Point target, std::chrono::milliseconds host_time) { take(SubmitAt{target, host_time}); }

void PhoneComposition::take(Input input) {
  waiting_.push_back(std::move(input));
  if (reporting_) {
    return;  // A callback of the input under way called; the input waits for its turn
  }

  reporting_ = true;
  while (!waiting_.empty()) {
    const Input next = std::move(waiting_.front());
    waiting_.pop_front();
    std::visit(
        [this](const auto& item) {
          using TInput = std::decay_t<decltype(item)>;
          if constexpr (std::is_same_v<TInput, game_boundary::Start>) {
            host_.forward(item);
          } else if constexpr (std::is_same_v<TInput, placement_link::GameStarted>) {
            takeGameStarted(item);
          } else if constexpr (std::is_same_v<TInput, game_boundary::StartRejected>) {
            players_.startRejected(item);
          } else if constexpr (std::is_same_v<TInput, round_authority::RoundConcluded>) {
            takeConcluded(item);
          } else if constexpr (std::is_same_v<TInput, DueOpportunitiesAt>) {
            takeDueOpportunities(item.host_time);
          } else if constexpr (std::is_same_v<TInput, SubmitAt>) {
            takeSubmission(item.target, item.host_time);
          } else if constexpr (std::is_same_v<TInput, game_boundary::HandoverProspectView>) {
            takeProspect(item);
          } else {
            takeFoodView(item);
          }
        },
        next);
  }
  reporting_ = false;
}

void PhoneComposition::takeGameStarted(const placement_link::GameStarted& started) {
  if (phase_ != GamePhase::NOT_STARTED) {
    return;
  }
  game_ = started;
  selections_ = order_selection_authority::startRound(started.round);
  phase_ = GamePhase::RUNNING;
  reportSelectionViewIfChanged(selectionViewAt(StepId{0}));
  if (started.prospect) {
    players_.handoverProspectUpdated(*started.prospect);
  }
  players_.foodViewUpdated(started.food_view);
}

void PhoneComposition::takeProspect(const game_boundary::HandoverProspectView& view) {
  if (phase_ == GamePhase::NOT_STARTED) {
    return;
  }
  players_.handoverProspectUpdated(view);
}

void PhoneComposition::takeFoodView(const game_boundary::FoodView& view) {
  if (phase_ == GamePhase::NOT_STARTED) {
    return;
  }
  players_.foodViewUpdated(view);
}

void PhoneComposition::takeConcluded(const round_authority::RoundConcluded& concluded) {
  if (phase_ != GamePhase::RUNNING) {
    return;
  }
  selections_ = order_selection_authority::cancel(std::move(*selections_));
  phase_ = GamePhase::CONCLUDED;
  players_.concluded(concluded);
  reportSelectionViewIfChanged(selectionViewAt(last_step_));
}

void PhoneComposition::takeDueOpportunities(std::chrono::milliseconds host_time) {
  if (phase_ != GamePhase::RUNNING) {
    return;
  }
  last_step_ = std::max(last_step_, pacing_policy::stepAt(host_time - game_->t0));
  const std::vector<StepId>& opportunities = transmission_schedule_policy::opportunitiesOfRound();
  std::vector<game_boundary::SelectionView> views;  // From each opportunity that takes place on, oldest first
  while (next_opportunity_ < opportunities.size() &&
         game_->t0 + pacing_policy::timeOfStep(opportunities[next_opportunity_]) <= host_time) {
    const StepId opportunity = opportunities[next_opportunity_];
    auto [selections, transmissions] = order_selection_authority::transmit(std::move(*selections_), opportunity);
    selections_ = std::move(selections);
    ++next_opportunity_;
    for (const OrderTransmitted& transmitted : transmissions) {
      players_.orderTransmitted(transmitted);
      host_.forward(transmitted);
    }
    views.push_back(selectionViewAt(opportunity));
  }
  for (const game_boundary::SelectionView& view : views) {
    reportSelectionViewIfChanged(view);
  }
}

game_boundary::SelectionView PhoneComposition::selectionViewAt(StepId step) const {
  const order_selection_authority::View selections = order_selection_authority::view(*selections_);
  auto selection = selections.selections.find(player_);
  return game_boundary::SelectionView{
      player_,
      selection != selections.selections.end() ? std::optional{selection->second} : std::nullopt,
      step,
      transmission_schedule_policy::opportunityOfSubmission(step),
      pacing_policy::STEP_INTERVAL};
}

void PhoneComposition::reportSelectionViewIfChanged(const game_boundary::SelectionView& view) {
  if (reported_selection_view_ && reported_selection_view_->selection == view.selection &&
      reported_selection_view_->opportunity_of_submission == view.opportunity_of_submission) {
    return;
  }
  reported_selection_view_ = view;
  players_.selectionViewUpdated(view);
}

void PhoneComposition::takeSubmission(Point target, std::chrono::milliseconds host_time) {
  takeDueOpportunities(host_time);
  if (std::optional<game_boundary::SubmissionRejectionReason> reason =
          admission_policy::submissionRejectionIn(phase_)) {
    players_.submissionOutcome(game_boundary::SubmissionRejected{player_, *reason});
    return;
  }

  auto [selections, submitted] = order_selection_authority::submit(
      std::move(*selections_),
      order_selection_authority::Submission{player_, target, pacing_policy::stepAt(host_time - game_->t0)});
  selections_ = std::move(selections);
  players_.submissionOutcome(
      game_boundary::SubmissionAccepted{submitted.player, submitted.order, submitted.submitted_at});
  players_.orderSubmitted(submitted);
  host_.forward(submitted);
  last_step_ = std::max(last_step_, submitted.submitted_at);
  reportSelectionViewIfChanged(selectionViewAt(submitted.submitted_at));
}

}  // namespace placements
}  // namespace orbital
}  // namespace snake

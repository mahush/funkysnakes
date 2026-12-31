#pragma once

#include <iterator>
#include <map>
#include <optional>
#include <utility>
#include <vector>

#include "domain/orbital/arena_events.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/order_selection_authority.hpp"
#include "domain/orbital/round_authority.hpp"

namespace snake {
namespace orbital {
namespace orbital_game_domain_application {
namespace mechanics {

struct StepObservations {
  game_boundary::StepReport report;
  std::vector<OrderTransmitted> transmitted;
};

struct Observations {
  std::optional<game_boundary::StartRejected> start_rejected;
  std::optional<game_boundary::SubmissionOutcome> submission;
  std::optional<OrderSubmitted> submitted;
  std::vector<StepObservations> steps;
  ArenaEvents end_of_round_events;
  std::optional<round_authority::RoundConcluded> concluded;
  std::optional<game_boundary::Views> views;
  std::vector<game_boundary::SelectionView> selection_views;
  std::vector<game_boundary::HandoverOutlookView> outlook_views;
  std::vector<game_boundary::FoodView> food_views;
};

inline Order orderOf(const OrderTransmitted& transmitted) {
  return Order{transmitted.round, transmitted.order, transmitted.player, transmitted.target};
}

inline std::map<PlayerId, Point> selectedTargets(const order_selection_authority::View& selections) {
  std::map<PlayerId, Point> targets;
  for (const auto& [player, selection] : selections.selections) {
    targets[player] = selection.order.target;
  }
  return targets;
}

inline std::map<PlayerId, Point> transmittedTargets(const std::vector<OrderTransmitted>& transmitted) {
  std::map<PlayerId, Point> targets;
  for (const OrderTransmitted& sent : transmitted) {
    targets[sent.player] = sent.target;
  }
  return targets;
}

/**
 * Admitted input: as later observations, only those of steps and their conclusion.
 */
inline Observations appendObservations(Observations observations, Observations later) {
  observations.steps.insert(observations.steps.end(),
                            std::make_move_iterator(later.steps.begin()),
                            std::make_move_iterator(later.steps.end()));
  observations.end_of_round_events.insert(observations.end_of_round_events.end(),
                                          std::make_move_iterator(later.end_of_round_events.begin()),
                                          std::make_move_iterator(later.end_of_round_events.end()));
  if (later.concluded) {
    observations.concluded = later.concluded;
  }
  observations.selection_views.insert(observations.selection_views.end(),
                                      std::make_move_iterator(later.selection_views.begin()),
                                      std::make_move_iterator(later.selection_views.end()));
  observations.food_views.insert(observations.food_views.end(),
                                 std::make_move_iterator(later.food_views.begin()),
                                 std::make_move_iterator(later.food_views.end()));
  return observations;
}

inline PlayerId playerOf(const game_boundary::SubmissionOutcome& outcome) {
  return std::visit([](const auto& item) { return item.player; }, outcome);
}

inline void deliver(const Observations& observations, const game_boundary::PlayersEndOutboundByPlayer& players) {
  if (observations.start_rejected) {
    players.at(observations.start_rejected->player).get().startRejected(*observations.start_rejected);
  }
  if (observations.submission) {
    players.at(playerOf(*observations.submission)).get().submissionOutcome(*observations.submission);
  }
  if (observations.submitted) {
    players.at(observations.submitted->player).get().orderSubmitted(*observations.submitted);
  }
  for (const StepObservations& step : observations.steps) {
    for (const OrderTransmitted& transmitted : step.transmitted) {
      players.at(transmitted.player).get().orderTransmitted(transmitted);
    }
  }
  if (observations.concluded) {
    for (const auto& [player, side] : players) {
      side.get().concluded(*observations.concluded);
    }
  }
}

inline void deliver(const Observations& observations, game_boundary::SharedScreenEndOutbound& shared_screen) {
  if (observations.submitted) {
    shared_screen.orderSubmitted(*observations.submitted);
  }
  for (const StepObservations& step : observations.steps) {
    shared_screen.stepReported(step.report);
    for (const OrderTransmitted& transmitted : step.transmitted) {
      shared_screen.orderTransmitted(transmitted);
    }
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
}

}  // namespace mechanics
}  // namespace orbital_game_domain_application
}  // namespace orbital
}  // namespace snake

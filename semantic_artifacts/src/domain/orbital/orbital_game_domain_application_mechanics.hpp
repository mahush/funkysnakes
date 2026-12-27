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

/**
 * @brief What one step caused: its report and the transmission records made at its opportunity
 */
struct StepObservations {
  game_boundary::StepReport report;
  std::vector<OrderTransmitted> transmitted;
};

/**
 * @brief Everything one interaction or execution input caused, in order of occurrence
 */
struct Observations {
  std::optional<game_boundary::StartRejected> start_rejected;  // For a rejected start
  std::optional<game_boundary::SubmissionOutcome> submission;  // For Submit
  std::optional<OrderSubmitted> submitted;  // For an accepted Submit: the Order Selection Authority's submission record
  std::vector<StepObservations> steps;      // Every step that ran, oldest first
  ArenaEvents end_of_round_events;          // Orders ended because the game concluded
  std::optional<round_authority::RoundConcluded> concluded;
  std::optional<game_boundary::Views> views;  // Views after the interaction, once started
  // Each player's view of the selection after every step that ran and after the input, once started, oldest first
  std::vector<game_boundary::SelectionView> selection_views;
  std::vector<game_boundary::HandoverProspectView> prospect_views;  // Each player's prospect, once started
  // The food view after every step that ran and after the input, once started, oldest first
  std::vector<game_boundary::FoodView> food_views;
};

/**
 * @brief The order a transmission carries, as the Arena Authority takes it
 */
inline Order orderOf(const OrderTransmitted& transmitted) {
  return Order{transmitted.round, transmitted.order, transmitted.player, transmitted.target};
}

/**
 * @brief Each player's selected target
 */
inline std::map<PlayerId, Point> selectedTargets(const order_selection_authority::View& selections) {
  std::map<PlayerId, Point> targets;
  for (const auto& [player, selection] : selections.selections) {
    targets[player] = selection.order.target;
  }
  return targets;
}

/**
 * @brief Each player's transmitted target; of several transmissions of a player, the latest
 */
inline std::map<PlayerId, Point> transmittedTargets(const std::vector<OrderTransmitted>& transmitted) {
  std::map<PlayerId, Point> targets;
  for (const OrderTransmitted& sent : transmitted) {
    targets[sent.player] = sent.target;
  }
  return targets;
}

/**
 * @brief Observations produced so far, followed by a later batch
 *
 * @param observations Earlier observations
 * @param later Observations of later steps and their conclusion
 * @return Both, in order of occurrence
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

/**
 * @brief The player a submission outcome names
 */
inline PlayerId playerOf(const game_boundary::SubmissionOutcome& outcome) {
  return std::visit([](const auto& item) { return item.player; }, outcome);
}

/**
 * @brief Hand the observations to the players' sides, each in order of occurrence: a fact to the side of the player it
 *        names, the conclusion to every side
 *
 * @param observations What one interaction or execution input caused
 * @param players Each player's side; one for every player the observations name
 */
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

/**
 * @brief Hand the observations to the shared screen's outbound interface, in order of occurrence
 *
 * @param observations What one interaction or execution input caused
 * @param shared_screen The shared screen
 */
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

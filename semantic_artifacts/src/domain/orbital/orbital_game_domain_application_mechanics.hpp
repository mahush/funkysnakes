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
  std::optional<game_boundary::StartRejected> start_rejected;  // For a refused Start
  std::optional<game_boundary::SubmissionOutcome> submission;  // For Submit
  std::optional<OrderSubmitted> submitted;  // For an accepted Submit: the Order Selection Authority's submission record
  std::vector<StepObservations> steps;      // Every step that ran, oldest first
  ArenaEvents end_of_round_events;          // Orders ended because the game concluded
  std::optional<round_authority::RoundConcluded> concluded;
  std::optional<game_boundary::Views> views;  // Views after the interaction, once started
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
  return observations;
}

/**
 * @brief Hand the observations to the players' outbound interface, in order of occurrence
 *
 * @param observations What one interaction or execution input caused
 * @param players The players' side
 */
inline void deliver(const Observations& observations, game_boundary::PlayersEndOutbound& players) {
  if (observations.start_rejected) {
    players.startRejected(*observations.start_rejected);
  }
  if (observations.submission) {
    players.submissionOutcome(*observations.submission);
  }
  if (observations.submitted) {
    players.orderSubmitted(*observations.submitted);
  }
  for (const StepObservations& step : observations.steps) {
    players.stepReported(step.report);
    for (const OrderTransmitted& transmitted : step.transmitted) {
      players.orderTransmitted(transmitted);
    }
  }
  if (!observations.end_of_round_events.empty()) {
    players.ordersEndedWithRound(observations.end_of_round_events);
  }
  if (observations.concluded) {
    players.concluded(*observations.concluded);
  }
  if (observations.views) {
    players.viewsUpdated(*observations.views);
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

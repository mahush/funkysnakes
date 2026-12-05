#pragma once

#include <optional>
#include <string>
#include <vector>

#include "domain/orbital/game_boundary.hpp"

namespace snake {
namespace orbital {

/**
 * @brief The players' side for tests: records everything the game reports, in order of occurrence
 */
struct RecordingPlayers : game_boundary::PlayersEndOutbound {
  void startRejected(const game_boundary::StartRejected& rejected) override {
    calls.push_back("startRejected");
    start_rejections.push_back(rejected);
  }

  void submissionOutcome(const game_boundary::SubmissionOutcome& outcome) override {
    calls.push_back("submissionOutcome");
    submissions.push_back(outcome);
  }

  void orderSubmitted(const OrderSubmitted& record) override {
    calls.push_back("orderSubmitted");
    submitted.push_back(record);
  }

  void stepReported(const game_boundary::StepReport& step) override {
    calls.push_back("stepReported");
    steps.push_back(step);
  }

  void orderTransmitted(const OrderTransmitted& record) override {
    calls.push_back("orderTransmitted");
    transmitted.push_back(record);
  }

  void ordersEndedWithRound(const ArenaEvents& events) override {
    calls.push_back("ordersEndedWithRound");
    ended_with_round.push_back(events);
  }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    calls.push_back("concluded");
    conclusions.push_back(concluded);
  }

  void viewsUpdated(const game_boundary::Views& updated) override {
    calls.push_back("viewsUpdated");
    views = updated;
  }

  /**
   * @brief Forget everything recorded so far, so that only what follows is observed
   */
  void clear() {
    calls.clear();
    start_rejections.clear();
    submissions.clear();
    submitted.clear();
    steps.clear();
    transmitted.clear();
    ended_with_round.clear();
    conclusions.clear();
    views.reset();
  }

  std::vector<std::string> calls;  // Names of the outbound calls, in the order they were made
  std::vector<game_boundary::StartRejected> start_rejections;
  std::vector<game_boundary::SubmissionOutcome> submissions;
  std::vector<OrderSubmitted> submitted;
  std::vector<game_boundary::StepReport> steps;
  std::vector<OrderTransmitted> transmitted;
  std::vector<ArenaEvents> ended_with_round;
  std::vector<round_authority::RoundConcluded> conclusions;
  std::optional<game_boundary::Views> views;  // The latest views
};

/**
 * @brief The shared screen for tests: records everything the game shows, in order of occurrence
 */
struct RecordingSharedScreen : game_boundary::SharedScreenEndOutbound {
  void orderSubmitted(const OrderSubmitted& record) override {
    calls.push_back("orderSubmitted");
    submitted.push_back(record);
  }

  void stepReported(const game_boundary::StepReport& step) override {
    calls.push_back("stepReported");
    steps.push_back(step);
  }

  void orderTransmitted(const OrderTransmitted& record) override {
    calls.push_back("orderTransmitted");
    transmitted.push_back(record);
  }

  void ordersEndedWithRound(const ArenaEvents& events) override {
    calls.push_back("ordersEndedWithRound");
    ended_with_round.push_back(events);
  }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    calls.push_back("concluded");
    conclusions.push_back(concluded);
  }

  void viewsUpdated(const game_boundary::Views& updated) override {
    calls.push_back("viewsUpdated");
    views = updated;
  }

  /**
   * @brief Forget everything recorded so far, so that only what follows is observed
   */
  void clear() {
    calls.clear();
    submitted.clear();
    steps.clear();
    transmitted.clear();
    ended_with_round.clear();
    conclusions.clear();
    views.reset();
  }

  std::vector<std::string> calls;  // Names of the outbound calls, in the order they were made
  std::vector<OrderSubmitted> submitted;
  std::vector<game_boundary::StepReport> steps;
  std::vector<OrderTransmitted> transmitted;
  std::vector<ArenaEvents> ended_with_round;
  std::vector<round_authority::RoundConcluded> conclusions;
  std::optional<game_boundary::Views> views;  // The latest views
};

}  // namespace orbital
}  // namespace snake

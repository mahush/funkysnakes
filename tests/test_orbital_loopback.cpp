// Tests for the loopback realization of distributed Orbital Orders: the host composition and two phone compositions,
// linked directly, run whole games beside the Domain Application, and what both report is compared.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

#include "domain/common/snake_model.hpp"
#include "domain/orbital/orbital_game_domain_application.hpp"
#include "domain/orbital/pacing_policy.hpp"
#include "orbital_loopback/host_composition.hpp"
#include "orbital_loopback/phone_composition.hpp"
#include "orbital_recording_ends.hpp"
#include "test_printers.hpp"

namespace snake {
namespace orbital {
namespace loopback {

using game_boundary::Start;
using game_boundary::Views;
using std::chrono::milliseconds;

namespace {

constexpr RoundId ROUND{1};
constexpr milliseconds T0{1000};  // Host game clock when the game started

RandomIntGeneratorFn makeFixedRandom() {
  return [](int /* min */, int max) { return max; };
}

// The host's side of a device's link, wired directly: a start reaches the host at T0
struct DirectLink : placement_link::PhoneToHost {
  void forward(const Start& start) override { host->start(start, T0); }
  void forward(const OrderSubmitted& submitted) override { host->forward(submitted); }
  void forward(const OrderTransmitted& transmitted) override { host->forward(transmitted); }

  HostComposition* host{nullptr};
};

// The host's end of a link that hands what the host tells a device straight to it, the prospect at the current host
// time
struct DirectDownlink : placement_link::HostToPhone {
  explicit DirectDownlink(PhoneComposition& device_composition) : device{device_composition} {}

  void gameStarted(const placement_link::GameStarted& started) override { device.gameStarted(started); }
  void startRejected(const game_boundary::StartRejected& rejected) override { device.startRejected(rejected); }
  void handoverProspectUpdated(const placement_link::HandoverProspectUpdated& updated) override {
    device.handoverProspectUpdated(updated, host_time);
  }
  void concluded(const round_authority::RoundConcluded& concluded) override { device.concluded(concluded); }

  PhoneComposition& device;
  milliseconds host_time{T0};
};

// The comparable content of the views: snakes (head, tail, direction, alive), food, executing targets and routes, step;
// selections and transmitted orders; points, handover chains and remaining steps; expected completions, routes and
// prospects
auto makeComparableViews(const Views& views) {
  std::map<PlayerId, std::tuple<Point, std::vector<Point>, Direction, bool>> snakes;
  for (const auto& [player, snake] : views.arena.snakes) {
    snakes[player] = {snake_model::head(snake),
                      snake_model::tail(snake),
                      snake_model::currentDirection(snake),
                      snake_model::alive(snake)};
  }
  std::map<PlayerId, std::pair<Point, std::vector<Direction>>> executing;
  for (const auto& [player, active] : views.arena.active) {
    executing[player] = {active.target, active.remaining_route};
  }
  std::map<PlayerId, std::tuple<int, int, int, int>> points;
  for (const auto& [player, score] : views.game.players) {
    points[player] = {score.banked, score.held, score.chain, score.next_handover};
  }
  // Across players the order of the transmitted orders carries no meaning
  std::vector<OrderTransmitted> transmitted = views.transmitted;
  std::sort(transmitted.begin(), transmitted.end(), [](const OrderTransmitted& lhs, const OrderTransmitted& rhs) {
    return std::make_pair(lhs.player, lhs.order.value) < std::make_pair(rhs.player, rhs.order.value);
  });
  return std::make_tuple(snakes,
                         views.arena.food,
                         executing,
                         views.arena.step,
                         views.selections.selections,
                         transmitted,
                         points,
                         views.game.remaining_steps,
                         views.expected_completions,
                         views.selected_routes,
                         views.transmitted_routes,
                         views.handover_prospects);
}

using ComparableViews = decltype(makeComparableViews(std::declval<Views>()));

// Players' submissions by the step they happen in, after the step's opportunity
using SubmissionsByStep = std::map<int, std::vector<std::pair<PlayerId, Point>>>;

/**
 * @brief What the reference and the host reported over a whole game
 */
struct WholeGame {
  std::vector<ComparableViews> reference_views;  // Shown on the shared screen after every step and its submissions
  std::vector<ComparableViews> host_views;
  std::vector<round_authority::HandoverGranted> reference_handovers;  // As reported with the steps, in order
  std::vector<round_authority::HandoverGranted> host_handovers;       // With the steps, then those counted on arrival
  std::map<PlayerId, std::vector<round_authority::RoundConcluded>> reference_conclusions;  // What each player learned
  std::map<PlayerId, std::vector<round_authority::RoundConcluded>> device_conclusions;     // What each device learned
  RecordingSharedScreen reference_shared_screen;  // What the reference showed on the shared screen
  RecordingSharedScreen host_shared_screen;       // What the host showed on the shared screen
};

/**
 * @brief Run a whole game in a Domain Application and in a host with two devices wired directly, both with the same
 *        randomness and the same submissions, each device transmitting at its opportunities on time
 */
WholeGame playWholeGame(SubmissionsByStep submissions) {
  namespace app = orbital_game_domain_application;
  WholeGame game;
  RecordingPlayers reference_player_a;
  RecordingPlayers reference_player_b;
  app::DomainApplication reference{
      game_boundary::PlayersEndOutboundByPlayer{{PLAYER_A, reference_player_a}, {PLAYER_B, reference_player_b}},
      game.reference_shared_screen,
      makeFixedRandom()};

  RecordingPlayers player_a;
  RecordingPlayers player_b;
  DirectLink link_a;
  DirectLink link_b;
  PhoneComposition phone_a{PLAYER_A, player_a, link_a};
  PhoneComposition phone_b{PLAYER_B, player_b, link_b};
  DirectDownlink downlink_a{phone_a};
  DirectDownlink downlink_b{phone_b};
  HostComposition host{game.host_shared_screen, {{PLAYER_A, downlink_a}, {PLAYER_B, downlink_b}}, makeFixedRandom()};
  link_a.host = &host;
  link_b.host = &host;
  std::map<PlayerId, PhoneComposition*> phones{{PLAYER_A, &phone_a}, {PLAYER_B, &phone_b}};

  reference.start(app::Start{PLAYER_A, ROUND});
  phone_a.start(Start{PLAYER_A, ROUND});
  for (int step = 1; step <= pacing_policy::LAST_STEP.value; ++step) {
    const milliseconds host_time = T0 + pacing_policy::timeOfStep(StepId{step});
    reference.elapse(app::TimeElapsed{pacing_policy::STEP_INTERVAL});
    downlink_a.host_time = host_time;
    downlink_b.host_time = host_time;
    host.runDueSteps(host_time);
    phone_a.transmitAtDueOpportunities(host_time);
    phone_b.transmitAtDueOpportunities(host_time);
    for (const auto& [player, target] : submissions[step]) {
      reference.submit(app::Submit{player, target});
      phones.at(player)->submit(target, host_time);
    }
    game.reference_views.push_back(makeComparableViews(*game.reference_shared_screen.views));
    game.host_views.push_back(makeComparableViews(*game.host_shared_screen.views));
  }

  for (const game_boundary::StepReport& step : game.reference_shared_screen.steps) {
    game.reference_handovers.insert(game.reference_handovers.end(), step.handovers.begin(), step.handovers.end());
  }
  for (const game_boundary::StepReport& step : game.host_shared_screen.steps) {
    game.host_handovers.insert(game.host_handovers.end(), step.handovers.begin(), step.handovers.end());
  }
  for (const TransmissionReceipt& receipt : host.record().receipts) {
    game.host_handovers.insert(game.host_handovers.end(), receipt.handovers.begin(), receipt.handovers.end());
  }
  game.reference_conclusions = {{PLAYER_A, reference_player_a.conclusions}, {PLAYER_B, reference_player_b.conclusions}};
  game.device_conclusions = {{PLAYER_A, player_a.conclusions}, {PLAYER_B, player_b.conclusions}};
  return game;
}

}  // namespace

/// @section HostComposition::runDueSteps
///
/// @subsection whole game
///
/// Whole games of the host and two devices beside the Domain Application

/// @brief With the devices wired directly, the views the host shows equal the reference's after every step
TEST(OrbitalLoopback, ShowsViewsOfDomainApplicationAfterEveryStep) {
  // When: the reference and the host run the whole game, the same players submitting in the same steps
  WholeGame game = playWholeGame({
      {5, {{PLAYER_A, Point{12, 8}}}},
      {30, {{PLAYER_B, Point{14, 20}}}},
      {45, {{PLAYER_A, Point{20, 3}}, {PLAYER_B, Point{2, 2}}}},
      {47, {{PLAYER_A, Point{2, 25}}}},
      {130, {{PLAYER_A, Point{25, 25}}, {PLAYER_B, Point{1, 14}}}},
      {590, {{PLAYER_B, Point{10, 10}}}},
      {599, {{PLAYER_A, Point{5, 5}}}},
  });

  // Then: the views agree after every step, and each device learned the reference's conclusion once
  EXPECT_EQ(game.host_views, game.reference_views);
  for (const PlayerId& player : {PlayerId{PLAYER_A}, PlayerId{PLAYER_B}}) {
    ASSERT_EQ(game.reference_conclusions.at(player).size(), 1U) << player;
    ASSERT_EQ(game.device_conclusions.at(player).size(), 1U) << player;
    EXPECT_EQ(game.device_conclusions.at(player).front().result, game.reference_conclusions.at(player).front().result)
        << player;
  }
}

/// @brief With the devices wired directly, records reach the host before the next step, so its shared screen shows
///        the records and steps the reference's shows
TEST(OrbitalLoopback, ShowsRecordsAndStepsOfDomainApplicationOnSharedScreen) {
  // When: the reference and the host run the whole game, the same players submitting in the same steps
  WholeGame game = playWholeGame({
      {5, {{PLAYER_A, Point{12, 8}}}},
      {30, {{PLAYER_B, Point{14, 20}}}},
      {45, {{PLAYER_A, Point{20, 3}}, {PLAYER_B, Point{2, 2}}}},
      {590, {{PLAYER_B, Point{10, 10}}}},
  });

  // Then: both shared screens showed the same submission and transmission records, steps and conclusion
  const RecordingSharedScreen& reference = game.reference_shared_screen;
  const RecordingSharedScreen& host = game.host_shared_screen;
  ASSERT_EQ(reference.submitted.size(), 5U);
  EXPECT_EQ(host.submitted, reference.submitted);
  EXPECT_EQ(host.transmitted, reference.transmitted);
  ASSERT_EQ(host.steps.size(), reference.steps.size());
  for (size_t i = 0; i < reference.steps.size(); ++i) {
    EXPECT_EQ(host.steps[i].step, reference.steps[i].step);
    EXPECT_EQ(host.steps[i].activations, reference.steps[i].activations);
    EXPECT_EQ(host.steps[i].events, reference.steps[i].events);
  }
  ASSERT_EQ(host.conclusions.size(), 1U);
  ASSERT_EQ(reference.conclusions.size(), 1U);
  EXPECT_EQ(host.conclusions.front().result, reference.conclusions.front().result);
}

/// @brief Handover scoring and prospects depend on the host's wiring of selections, waiting transmissions and steps
TEST(OrbitalLoopback, CountsHandoverChainAsDomainApplicationDoes) {
  // When: both run the whole game; A's order 1 completes in step 25, its successor 2, submitted in step 23, is
  //       transmitted in step 40 and completes in step 46, and its successor 3, submitted in step 45, is transmitted
  //       in step 59
  WholeGame game = playWholeGame({
      {1, {{PLAYER_A, Point{3, 11}}}},
      {23, {{PLAYER_A, Point{24, 11}}}},
      {45, {{PLAYER_A, Point{14, 11}}}},
  });

  // Then: the reference counts a chain of two handovers, the second with twice the bonus, the host counts the same,
  //       and the views agree after every step
  EXPECT_EQ(game.reference_handovers,
            (std::vector<round_authority::HandoverGranted>{{PLAYER_A, OrderNumber{2}, 1, 10},
                                                           {PLAYER_A, OrderNumber{3}, 2, 20}}));
  EXPECT_EQ(game.host_handovers, game.reference_handovers);
  EXPECT_EQ(game.host_views, game.reference_views);
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

// Tests for the host composition of a distributed Orbital realization: driven through its interfaces only (start,
// steps, the devices' forwarded facts), observed through what it reports, tells the devices and records.

#include <gtest/gtest.h>

#include <chrono>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include "domain/orbital/order_selection_authority.hpp"
#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "orbital_placements/host_composition.hpp"
#include "orbital_recording_ends.hpp"
#include "test_printers.hpp"

namespace snake {
namespace orbital {
namespace placements {

using game_boundary::Start;
using placement_link::GameStarted;
using platform::phone_fact_reception_authority::DiscardedTransmission;
using platform::phone_fact_reception_authority::LateTransmission;
using platform::phone_fact_reception_authority::Rejection;
using platform::phone_fact_reception_authority::SupersededTransmission;
using round_authority::HandoverProspect;
using std::chrono::milliseconds;

namespace {

constexpr RoundId ROUND{1};
constexpr milliseconds T0{1000};  // Host game clock when the game started

RandomIntGeneratorFn makeFixedRandom() {
  return [](int /* min */, int max) { return max; };
}

OrderSubmitted makeOrderSubmitted(const PlayerId& player, int order, Point target, int submitted_at) {
  return OrderSubmitted{ROUND, OrderNumber{order}, player, target, StepId{submitted_at}, std::nullopt};
}

OrderTransmitted makeOrderTransmitted(const PlayerId& player, int order, Point target, int transmitted_at) {
  return OrderTransmitted{
      ROUND, OrderNumber{order}, player, target, StepId{transmitted_at}, StepId{transmitted_at}, std::nullopt};
}

// A player's device for tests: records what the host tells it, into a call log shared with the players' side
struct RecordingPhone : placement_link::HostToPhone {
  RecordingPhone(std::string name, std::vector<std::string>& calls) : name{std::move(name)}, calls{calls} {}

  void gameStarted(const GameStarted& started) override {
    calls.push_back(name + ".gameStarted");
    device_calls.push_back("gameStarted");
    starts.push_back(started);
  }

  void startRejected(const game_boundary::StartRejected& rejected) override {
    calls.push_back(name + ".startRejected");
    device_calls.push_back("startRejected");
    start_rejections.push_back(rejected);
  }

  // Kept out of the calls shared with the shared screen, which the prospects follow
  void handoverProspectUpdated(const game_boundary::HandoverProspectView& view) override {
    device_calls.push_back("handoverProspectUpdated");
    prospects.push_back(view);
  }

  // Kept out of the calls shared with the shared screen, which the food views follow
  void foodViewUpdated(const game_boundary::FoodView& view) override {
    device_calls.push_back("foodViewUpdated");
    food_views.push_back(view);
  }

  void concluded(const round_authority::RoundConcluded& concluded) override {
    calls.push_back(name + ".concluded");
    device_calls.push_back("concluded");
    conclusions.push_back(concluded);
  }

  std::string name;
  std::vector<std::string>& calls;        // Shared with the shared screen
  std::vector<std::string> device_calls;  // This device's calls only, in order
  std::vector<GameStarted> starts;
  std::vector<game_boundary::StartRejected> start_rejections;
  std::vector<round_authority::RoundConcluded> conclusions;
  std::vector<game_boundary::HandoverProspectView> prospects;  // The prospects told, in order
  std::vector<game_boundary::FoodView> food_views;             // The food views told, in order
};

// A shared screen that forwards a submission record to the host as soon as it shows the first step
struct ForwardingOnFirstStep : RecordingSharedScreen {
  void stepReported(const game_boundary::StepReport& step) override {
    RecordingSharedScreen::stepReported(step);
    if (!has_forwarded) {
      has_forwarded = true;
      host->forward(makeOrderSubmitted(PLAYER_A, 1, Point{12, 8}, 1));
    }
  }

  HostComposition* host{nullptr};
  bool has_forwarded{false};
};

/**
 * @brief One host with fixed randomness, the players' side and two devices that record what it reports and tells
 */
class HostCompositionTest : public ::testing::Test {
 protected:
  HostCompositionTest()
      : phone_a_{"phoneA", shared_screen_.calls},
        phone_b_{"phoneB", shared_screen_.calls},
        host_{shared_screen_, {{PLAYER_A, phone_a_}, {PLAYER_B, phone_b_}}, makeFixedRandom()},
        steps_reached_{0} {}

  void startGame() { host_.start(Start{PLAYER_A, ROUND}, T0); }

  // Let the host time reach the time of the next step
  void runNextStep() {
    ++steps_reached_;
    host_.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{steps_reached_}));
  }

  void runSteps(int count) {
    for (int i = 0; i < count; ++i) {
      runNextStep();
    }
  }

  // Run steps one at a time until the host reports the conclusion
  void runToConclusion() {
    while (steps_reached_ < pacing_policy::LAST_STEP.value && shared_screen_.conclusions.empty()) {
      runNextStep();
    }
  }

  RecordingSharedScreen shared_screen_;
  RecordingPhone phone_a_;
  RecordingPhone phone_b_;
  HostComposition host_;
  int steps_reached_;  // Steps whose time the host time has reached
};

}  // namespace

/// @section HostComposition::start

TEST_F(HostCompositionTest, TellsEveryDeviceOfStartAfterItsViews) {
  // When: the host starts the game at T0
  startGame();

  // Then: the shared screen shows the views, then each device learns the round and T0
  EXPECT_EQ(shared_screen_.calls,
            (std::vector<std::string>{"viewsUpdated", "phoneA.gameStarted", "phoneB.gameStarted"}));
  EXPECT_EQ(phone_a_.starts.size(), 1U);
  EXPECT_EQ(phone_a_.starts.front().round, ROUND);
  EXPECT_EQ(phone_a_.starts.front().t0, T0);
  EXPECT_EQ(phone_b_.starts.size(), 1U);
}

/// @brief A rejected start is its player's outcome; the shared screen keeps showing the running game
TEST_F(HostCompositionTest, TellsOnlyStartingDeviceOfRejectedStart) {
  // Given: the game started, and only what follows is observed
  startGame();
  shared_screen_.clear();

  // When: player B starts a game
  host_.start(Start{PLAYER_B, RoundId{2}}, T0 + milliseconds{500});

  // Then: the shared screen shows the views of the running game, then only B's device learns that its start was
  // rejected
  EXPECT_EQ(shared_screen_.calls, (std::vector<std::string>{"viewsUpdated", "phoneB.startRejected"}));
  ASSERT_EQ(phone_b_.start_rejections.size(), 1U);
  EXPECT_EQ(phone_b_.start_rejections.front().player, PLAYER_B);
  EXPECT_EQ(phone_b_.start_rejections.front().reason, game_boundary::StartRejectionReason::ALREADY_STARTED);
  EXPECT_EQ(shared_screen_.views->arena.step, StepId{0});
}

/// @section HostComposition::runDueSteps

TEST_F(HostCompositionTest, ReportsNothingBeforeGameStarted) {
  // When: the host time reaches the time of step 1 before the game started
  host_.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{1}));

  // Then: nothing is reported
  EXPECT_TRUE(shared_screen_.calls.empty());
}

TEST_F(HostCompositionTest, RunsEveryDueStepInOrder) {
  // Given: the game started
  startGame();
  shared_screen_.clear();

  // When: the host time reaches the time of step 3 at once
  host_.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{3}));

  // Then: steps 1 to 3 are shown in order, followed by the views once
  EXPECT_EQ(shared_screen_.calls,
            (std::vector<std::string>{"stepReported", "stepReported", "stepReported", "viewsUpdated"}));
  ASSERT_EQ(shared_screen_.steps.size(), 3U);
  EXPECT_EQ(shared_screen_.steps.front().step, StepId{1});
  EXPECT_EQ(shared_screen_.steps.back().step, StepId{3});
}

/// @brief The steps are timed from the start time T0, not from zero
TEST_F(HostCompositionTest, RunsNoStepBeforeItsTime) {
  // Given: the game started
  startGame();
  shared_screen_.clear();

  // When: the host time is just before the time of step 1
  host_.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{1}) - milliseconds{1});

  // Then: only the views are shown, still before step 1
  EXPECT_EQ(shared_screen_.calls, (std::vector<std::string>{"viewsUpdated"}));
  EXPECT_EQ(shared_screen_.views->arena.step, StepId{0});
}

TEST_F(HostCompositionTest, RunsNoStepAgainForEarlierTime) {
  // Given: steps 1 and 2 ran
  startGame();
  runSteps(2);
  shared_screen_.clear();

  // When: the host time given is that of step 1 again
  host_.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{1}));

  // Then: only the unchanged views are shown
  EXPECT_EQ(shared_screen_.calls, (std::vector<std::string>{"viewsUpdated"}));
  EXPECT_EQ(shared_screen_.views->arena.step, StepId{2});
}

TEST_F(HostCompositionTest, HandsTransmissionToArenaInItsScheduledStep) {
  // Given: A's order transmitted in step 1 arrived before step 1 ran
  startGame();
  host_.forward(makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, 1));
  runNextStep();

  // When: step 2, its scheduled step, runs
  runNextStep();

  // Then: the order is activated in step 2, no longer waits, and nothing is recorded as late
  const game_boundary::StepReport& step = shared_screen_.steps.back();
  EXPECT_EQ(step.step, StepId{2});
  ASSERT_EQ(step.activations.size(), 1U);
  EXPECT_TRUE(std::holds_alternative<OrderActivated>(step.activations.front()));
  EXPECT_TRUE(shared_screen_.views->transmitted.empty());
  EXPECT_EQ(shared_screen_.views->arena.executing.count(PLAYER_A), 1U);
  EXPECT_TRUE(host_.record().late.empty());
}

TEST_F(HostCompositionTest, RecordsLateTransmission) {
  // Given: steps 1 and 2 ran, then A's order transmitted in step 1 arrived, after its scheduled step 2
  startGame();
  runSteps(2);
  const OrderTransmitted transmitted = makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, 1);
  host_.forward(transmitted);

  // When: step 3 runs
  runNextStep();

  // Then: the order is activated in step 3 and recorded as late for it
  EXPECT_EQ(shared_screen_.steps.back().activations.size(), 1U);
  EXPECT_EQ(host_.record().late, (std::vector<LateTransmission>{{transmitted, StepId{3}}}));
}

TEST_F(HostCompositionTest, RecordsSupersededTransmission) {
  // Given: after step 2, A's late order 1 and its order 2 due in step 3 arrived
  startGame();
  runSteps(2);
  const OrderTransmitted older = makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, 1);
  host_.forward(older);
  host_.forward(makeOrderTransmitted(PLAYER_A, 2, Point{20, 3}, 2));

  // When: step 3 runs
  runNextStep();

  // Then: order 2 is activated, and order 1 is recorded as superseded by it in step 3
  ASSERT_EQ(shared_screen_.steps.back().activations.size(), 1U);
  EXPECT_EQ(std::get<OrderActivated>(shared_screen_.steps.back().activations.front()).order, OrderNumber{2});
  EXPECT_EQ(host_.record().superseded, (std::vector<SupersededTransmission>{{older, OrderNumber{2}, StepId{3}}}));
}

TEST_F(HostCompositionTest, RecordsTransmissionsDiscardedAtConclusion) {
  // Given: A's order transmitted in the last step arrived early, before that step ran
  startGame();
  const OrderTransmitted early = makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, pacing_policy::LAST_STEP.value);
  host_.forward(early);

  // When: the game runs to its conclusion
  runToConclusion();

  // Then: the order is recorded as discarded
  EXPECT_EQ(host_.record().discarded, (std::vector<DiscardedTransmission>{{early}}));
}

/// @brief The views the shared screen shows last are the concluded ones, before any device learns of the conclusion
TEST_F(HostCompositionTest, TellsEveryDeviceOfConclusionAfterItsReport) {
  // Given: the game started
  startGame();
  shared_screen_.clear();

  // When: the game runs to its conclusion
  runToConclusion();

  // Then: the shared screen shows the concluding step, the conclusion and the views, then each device learns of it
  ASSERT_GE(shared_screen_.calls.size(), 5U);
  EXPECT_EQ(
      std::vector<std::string>(shared_screen_.calls.end() - 5, shared_screen_.calls.end()),
      (std::vector<std::string>{"stepReported", "concluded", "viewsUpdated", "phoneA.concluded", "phoneB.concluded"}));
  EXPECT_EQ(shared_screen_.steps.back().step, pacing_policy::LAST_STEP);
  EXPECT_EQ(phone_a_.conclusions.size(), 1U);
  EXPECT_EQ(phone_b_.conclusions.size(), 1U);
}

TEST_F(HostCompositionTest, ShowsOrdersEndedWithRound) {
  // Given: A's order executes with a long route when the game is about to conclude
  startGame();
  runSteps(pacing_policy::LAST_STEP.value - 3);
  host_.forward(makeOrderTransmitted(PLAYER_A, 1, Point{1, 25}, pacing_policy::LAST_STEP.value - 3));
  shared_screen_.clear();

  // When: the game runs to its conclusion
  runToConclusion();

  // Then: the shared screen shows the executing order ending with the round before the conclusion
  EXPECT_EQ(shared_screen_.ended_with_round.size(), 1U);
  ASSERT_GE(shared_screen_.calls.size(), 6U);
  EXPECT_EQ(std::vector<std::string>(shared_screen_.calls.end() - 6, shared_screen_.calls.end() - 2),
            (std::vector<std::string>{"stepReported", "ordersEndedWithRound", "concluded", "viewsUpdated"}));
}

TEST_F(HostCompositionTest, RunsNoStepAfterConclusion) {
  // Given: the game concluded
  startGame();
  runToConclusion();
  shared_screen_.clear();

  // When: the host time reaches the time another step would have
  host_.runDueSteps(T0 + pacing_policy::timeOfStep(pacing_policy::LAST_STEP) + pacing_policy::STEP_INTERVAL);

  // Then: only the unchanged views are shown, and no device is told anything
  EXPECT_EQ(shared_screen_.calls, (std::vector<std::string>{"viewsUpdated"}));
  EXPECT_EQ(shared_screen_.views->arena.step, pacing_policy::LAST_STEP);
}

/// @brief A report never mixes two inputs, so the last views are always the current ones
TEST(HostComposition, TakesInputFromWithinReportAfterIt) {
  // Given: a started host whose shared screen forwards a submission on showing the first step
  std::vector<std::string> calls;
  RecordingPhone phone{"phone", calls};
  ForwardingOnFirstStep shared_screen;
  HostComposition host{shared_screen, {{PLAYER_A, phone}}, makeFixedRandom()};
  shared_screen.host = &host;
  host.start(Start{PLAYER_A, ROUND}, T0);
  shared_screen.clear();

  // When: step 1 runs
  host.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{1}));

  // Then: the step's report is complete before the forwarded submission is shown, in views of its own
  EXPECT_EQ(shared_screen.calls,
            (std::vector<std::string>{"stepReported", "viewsUpdated", "orderSubmitted", "viewsUpdated"}));
  EXPECT_EQ(shared_screen.views->selections.selections.count(PLAYER_A), 1U);
}

/// @subsection handover prospects

/// @brief Before the game a device has no prospect to show
TEST_F(HostCompositionTest, TellsNoDeviceAProspectBeforeGameStarted) {
  // When: the host time reaches the time of step 1 before the game started
  host_.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{1}));

  // Then: no device is told anything
  EXPECT_TRUE(phone_a_.device_calls.empty());
  EXPECT_TRUE(phone_b_.device_calls.empty());
}

/// @brief Each device learns its player's prospect with the start, so no further message follows it
TEST_F(HostCompositionTest, TellsEachDeviceItsPlayersProspectWithStart) {
  // When: the host starts the game
  startGame();

  // Then: each device learns of the start only, with its player having no handover prospect from step 0 on
  EXPECT_EQ(phone_a_.device_calls, (std::vector<std::string>{"gameStarted"}));
  EXPECT_EQ(phone_a_.starts.front().prospect,
            (game_boundary::HandoverProspectView{PLAYER_A, StepId{0}, HandoverProspect::NONE}));
  EXPECT_EQ(phone_b_.device_calls, (std::vector<std::string>{"gameStarted"}));
  EXPECT_EQ(phone_b_.starts.front().prospect,
            (game_boundary::HandoverProspectView{PLAYER_B, StepId{0}, HandoverProspect::NONE}));
}

/// @brief A device learns its player's prospect when the Round Authority's answer changes, not after every step
TEST_F(HostCompositionTest, TellsDeviceItsPlayersProspectWhenItChanges) {
  // Given: the game started and A's order transmitted in step 1 arrived
  startGame();
  host_.forward(makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, 1));

  // When: steps 1 to 3 run, and the order executes from step 2 on
  runSteps(3);

  // Then: A's device learns that a successor chosen from step 2 on would hand over; B's device, whose prospect stayed,
  // nothing
  EXPECT_EQ(phone_a_.prospects,
            (std::vector<game_boundary::HandoverProspectView>{{PLAYER_A, StepId{2}, HandoverProspect::CHOOSE_NOW}}));
  EXPECT_TRUE(phone_b_.prospects.empty());
}

/// @subsection food views

/// @brief Each device learns the food by id with the start, so no further message follows it
TEST_F(HostCompositionTest, TellsEveryDeviceTheFoodWithStart) {
  // When: the host starts the game, with food at (27,27)
  startGame();

  // Then: each device learns of the start only, with the food at (27,27) holding 0
  EXPECT_EQ(phone_a_.device_calls, (std::vector<std::string>{"gameStarted"}));
  EXPECT_EQ(phone_a_.starts.front().food_view, (game_boundary::FoodView{{{FoodId{0}, Point{27, 27}}}}));
  EXPECT_EQ(phone_b_.device_calls, (std::vector<std::string>{"gameStarted"}));
  EXPECT_EQ(phone_b_.starts.front().food_view, (game_boundary::FoodView{{{FoodId{0}, Point{27, 27}}}}));
}

/// @brief A food view names no step, so a call that runs several steps tells the food of each step that changed it,
/// as the Domain Application reports it
TEST_F(HostCompositionTest, TellsEveryDeviceTheFoodOfEachStepThatChangedIt) {
  // Given: the game started and A's order to the food at (27,27), transmitted in step 1, arrived
  startGame();
  host_.forward(makeOrderTransmitted(PLAYER_A, 1, Point{27, 27}, 1));

  // When: the host time reaches step 40 at once
  host_.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{40}));

  // Then: each device learns the food after step 26, which added food holding 1, and after step 37, in which A took
  // the food holding 0
  const std::vector<game_boundary::FoodView> food_views{{{{FoodId{0}, Point{27, 27}}, {FoodId{1}, Point{26, 16}}}},
                                                        {{{FoodId{1}, Point{26, 16}}}}};
  EXPECT_EQ(phone_a_.food_views, food_views);
  EXPECT_EQ(phone_b_.food_views, food_views);
}

/// @brief A food view holds until a later one, so food that did not change is not told again
TEST_F(HostCompositionTest, TellsNoDeviceAFoodViewWhileItsFoodStays) {
  // Given: the game started
  startGame();

  // When: steps 1 to 20 run, in which the food stays
  runSteps(20);

  // Then: no device is told a food view
  EXPECT_TRUE(phone_a_.food_views.empty());
  EXPECT_TRUE(phone_b_.food_views.empty());
}

/// @section HostComposition::forward(OrderSubmitted)

TEST_F(HostCompositionTest, ShowsForwardedSelection) {
  // Given: the game started
  startGame();

  // When: A's device forwards its submission record
  host_.forward(makeOrderSubmitted(PLAYER_A, 1, Point{12, 8}, 3));

  // Then: the views show it as A's selection, with its route
  const order_selection_authority::Selection& selection = shared_screen_.views->selections.selections.at(PLAYER_A);
  EXPECT_EQ(selection.order, (Order{ROUND, OrderNumber{1}, PLAYER_A, Point{12, 8}}));
  EXPECT_EQ(selection.submitted_at, StepId{3});
  EXPECT_EQ(shared_screen_.views->selected_routes.count(PLAYER_A), 1U);
}

TEST_F(HostCompositionTest, ShowsReceivedSubmissionRecordOnSharedScreen) {
  // Given: the game started, and only what follows is observed
  startGame();
  shared_screen_.clear();

  // When: A's device forwards its submission record
  const OrderSubmitted submitted = makeOrderSubmitted(PLAYER_A, 1, Point{12, 8}, 3);
  host_.forward(submitted);

  // Then: the shared screen shows the record, then the views
  EXPECT_EQ(shared_screen_.calls, (std::vector<std::string>{"orderSubmitted", "viewsUpdated"}));
  EXPECT_EQ(shared_screen_.submitted, (std::vector<OrderSubmitted>{submitted}));
}

/// @brief The selection view is a projection: it shows what the devices' Order Selection Authorities hold
TEST_F(HostCompositionTest, ShowsSelectionsAsOrderSelectionAuthorityHoldsThem) {
  // Given: the game started
  startGame();

  // When: A and B submit, A replaces its selection, both are transmitted, and A submits again, each record forwarded
  order_selection_authority::State selections = order_selection_authority::startRound(ROUND);
  auto forward_submit_fn = [&](const PlayerId& player, Point target, int at) {
    auto [next, submitted] = order_selection_authority::submit(
        std::move(selections), order_selection_authority::Submission{player, target, StepId{at}});
    selections = std::move(next);
    host_.forward(submitted);
  };
  forward_submit_fn(PLAYER_A, Point{12, 8}, 2);
  forward_submit_fn(PLAYER_B, Point{14, 20}, 5);
  forward_submit_fn(PLAYER_A, Point{20, 3}, 9);
  auto [after_transmit, transmissions] = order_selection_authority::transmit(std::move(selections), StepId{21});
  selections = std::move(after_transmit);
  for (const OrderTransmitted& transmitted : transmissions) {
    host_.forward(transmitted);
  }
  forward_submit_fn(PLAYER_A, Point{2, 25}, 22);

  // Then: the host shows the selections the Order Selection Authority's view shows
  EXPECT_EQ(shared_screen_.views->selections.selections, order_selection_authority::view(selections).selections);
}

/// @brief The host clears its projection in the step the reference cancels the selections
TEST_F(HostCompositionTest, ClearsSelectionsAtConclusionAsCancelDoes) {
  // Given: A's selection is shown
  startGame();
  auto [selections, submitted] = order_selection_authority::submit(
      order_selection_authority::startRound(ROUND),
      order_selection_authority::Submission{PLAYER_A, Point{12, 8}, StepId{pacing_policy::LAST_STEP.value - 5}});
  host_.forward(submitted);

  // When: the game runs to its conclusion
  runToConclusion();

  // Then: the host shows the selections the Order Selection Authority's view shows after cancel
  EXPECT_EQ(shared_screen_.views->selections.selections,
            order_selection_authority::view(order_selection_authority::cancel(std::move(selections))).selections);
}

TEST_F(HostCompositionTest, RecordsRoundNotStartedReceiptOfSubmissionBeforeStart) {
  // When: a submission record arrives before the game started
  const OrderSubmitted submitted = makeOrderSubmitted(PLAYER_A, 1, Point{12, 8}, 0);
  host_.forward(submitted);

  // Then: its receipt is recorded with the rejection ROUND_NOT_STARTED, and nothing is reported
  EXPECT_EQ(host_.record().submission_receipts,
            (std::vector<SubmissionReceipt>{{submitted, Rejection::ROUND_NOT_STARTED}}));
  EXPECT_TRUE(shared_screen_.calls.empty());
}

/// @brief A device that has not heard of the conclusion yet may still accept a submission; the host shows none
TEST_F(HostCompositionTest, ShowsNoSubmissionArrivingAfterConclusion) {
  // Given: the game concluded
  startGame();
  runToConclusion();

  // When: A's submission record arrives
  const OrderSubmitted submitted = makeOrderSubmitted(PLAYER_A, 1, Point{12, 8}, pacing_policy::LAST_STEP.value);
  host_.forward(submitted);

  // Then: no selection is shown, not even on the shared screen, and its receipt is recorded with the rejection
  //       ROUND_CONCLUDED
  EXPECT_TRUE(shared_screen_.views->selections.selections.empty());
  EXPECT_TRUE(shared_screen_.submitted.empty());
  EXPECT_EQ(host_.record().submission_receipts,
            (std::vector<SubmissionReceipt>{{submitted, Rejection::ROUND_CONCLUDED}}));
}

/// @section HostComposition::forward(OrderTransmitted)

TEST_F(HostCompositionTest, EndsShowingSelectionOnItsTransmission) {
  // Given: A's selection is shown
  startGame();
  host_.forward(makeOrderSubmitted(PLAYER_A, 1, Point{12, 8}, 0));

  // When: its transmission arrives
  const OrderTransmitted transmitted = makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, 1);
  host_.forward(transmitted);

  // Then: it is no longer shown as selected but as transmitted, with its route
  EXPECT_TRUE(shared_screen_.views->selections.selections.empty());
  EXPECT_EQ(shared_screen_.views->transmitted, (std::vector<OrderTransmitted>{transmitted}));
  EXPECT_EQ(shared_screen_.views->transmitted_routes.count(PLAYER_A), 1U);
}

/// @brief A transmission reaches the host after its step, so the shared screen shows it only on its arrival
TEST_F(HostCompositionTest, ShowsReceivedTransmissionRecordOnSharedScreen) {
  // Given: step 1 ran, and only what follows is observed
  startGame();
  runNextStep();
  shared_screen_.clear();

  // When: A's transmission of step 1 arrives
  const OrderTransmitted transmitted = makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, 1);
  host_.forward(transmitted);

  // Then: the shared screen shows the record, then the views
  EXPECT_EQ(shared_screen_.calls, (std::vector<std::string>{"orderTransmitted", "viewsUpdated"}));
  EXPECT_EQ(shared_screen_.transmitted, (std::vector<OrderTransmitted>{transmitted}));
}

TEST_F(HostCompositionTest, RecordsReceiptOfTransmission) {
  // Given: the game started
  startGame();

  // When: A's transmission arrives
  const OrderTransmitted transmitted = makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, 1);
  host_.forward(transmitted);

  // Then: its receipt is recorded, with no handover counted
  EXPECT_EQ(host_.record().receipts, (std::vector<TransmissionReceipt>{{transmitted, std::nullopt, {}}}));
}

/// @brief A transmission lost at the conclusion counts as reported through its receipt
TEST_F(HostCompositionTest, RecordsRoundConcludedReceiptAfterConclusion) {
  // Given: the game concluded
  startGame();
  runToConclusion();

  // When: A's transmission of the last opportunity arrives
  const OrderTransmitted transmitted = makeOrderTransmitted(
      PLAYER_A, 1, Point{12, 8}, transmission_schedule_policy::opportunitiesOfRound().back().value);
  host_.forward(transmitted);

  // Then: its receipt is recorded with the rejection ROUND_CONCLUDED, nothing waits, and the shared screen does not
  // show
  //       the record
  EXPECT_EQ(host_.record().receipts, (std::vector<TransmissionReceipt>{{transmitted, Rejection::ROUND_CONCLUDED, {}}}));
  EXPECT_TRUE(shared_screen_.views->transmitted.empty());
  EXPECT_TRUE(shared_screen_.transmitted.empty());
}

/// @brief A transmission can reach a host that has not started, e.g. after a restart; it takes no effect
TEST_F(HostCompositionTest, RecordsRoundNotStartedReceiptOfTransmissionBeforeStart) {
  // When: a transmission arrives before the game started
  const OrderTransmitted transmitted = makeOrderTransmitted(PLAYER_A, 1, Point{12, 8}, 1);
  host_.forward(transmitted);

  // Then: its receipt is recorded with the rejection ROUND_NOT_STARTED, and nothing is reported
  EXPECT_EQ(host_.record().receipts,
            (std::vector<TransmissionReceipt>{{transmitted, Rejection::ROUND_NOT_STARTED, {}}}));
  EXPECT_TRUE(shared_screen_.calls.empty());
}

}  // namespace placements
}  // namespace orbital
}  // namespace snake

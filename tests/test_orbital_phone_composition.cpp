#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "orbital_placements/phone_composition.hpp"
#include "orbital_recording_ends.hpp"

namespace snake {
namespace orbital {
namespace placements {

using game_boundary::FoodView;
using game_boundary::HandoverProspectView;
using game_boundary::SelectionView;
using game_boundary::SubmissionAccepted;
using game_boundary::SubmissionRejected;
using game_boundary::SubmissionRejectionReason;
using placement_link::GameStarted;
using placement_link::PhoneToHost;
using round_authority::HandoverProspect;
using std::chrono::milliseconds;

namespace {

constexpr RoundId ROUND{1};
constexpr milliseconds T0{1000};  // Host game clock when the game started

using Forwarded = std::variant<OrderSubmitted, OrderTransmitted>;

// The host's side of the placement link: keeps what the device forwards, in order
class RecordingHost : public PhoneToHost {
 public:
  void forward(const game_boundary::Start& start) override { starts.push_back(start); }
  void forward(const OrderSubmitted& submitted) override { forwarded.emplace_back(submitted); }
  void forward(const OrderTransmitted& transmitted) override { forwarded.emplace_back(transmitted); }

  std::vector<game_boundary::Start> starts;
  std::vector<Forwarded> forwarded;  // Records, in order
};

// Host game clock at the time a step falls due, plus an offset into the step
milliseconds atStep(int step, milliseconds offset = milliseconds{0}) {
  return T0 + pacing_policy::timeOfStep(StepId{step}) + offset;
}

// A player's side that submits another target as soon as it learns of its first submission's outcome
struct SubmittingOnFirstOutcome : RecordingPlayers {
  void submissionOutcome(const game_boundary::SubmissionOutcome& outcome) override {
    RecordingPlayers::submissionOutcome(outcome);
    if (phone != nullptr && submissions.size() == 1) {
      phone->submit(Point{8, 1}, atStep(0, milliseconds{150}));
    }
  }

  PhoneComposition* phone{nullptr};
};

class PhoneCompositionTest : public ::testing::Test {
 protected:
  PhoneCompositionTest() : phone_{PLAYER_A, players_, host_} {}

  // The host started the game
  void startGame() { phone_.gameStarted(GameStarted{ROUND, T0, std::nullopt, {}}); }

  RecordingPlayers players_;
  RecordingHost host_;
  PhoneComposition phone_;
};

}  // namespace

/// @section PhoneComposition::submit

TEST_F(PhoneCompositionTest, RejectsSubmissionBeforeGameStarted) {
  // When: the player submits before the host started the game
  phone_.submit(Point{3, 4}, atStep(0));

  // Then: it is rejected, and nothing else is reported or forwarded
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"submissionOutcome"}));
  EXPECT_EQ(std::get<SubmissionRejected>(players_.submissions.front()).reason, SubmissionRejectionReason::NOT_STARTED);
  EXPECT_TRUE(host_.forwarded.empty());
}

/// @brief The time a submission happened decides its step, not when the host learns of it
TEST_F(PhoneCompositionTest, SelectsSubmissionInStepOfItsTime) {
  // Given: the game started
  startGame();

  // When: the player submits halfway through step 22
  phone_.submit(Point{3, 4}, atStep(22, milliseconds{100}));

  // Then: it is accepted in step 22, and its submission record is forwarded
  ASSERT_EQ(players_.submissions.size(), 1U);
  const SubmissionAccepted& accepted = std::get<SubmissionAccepted>(players_.submissions.front());
  EXPECT_EQ(accepted.order, OrderNumber{1});
  EXPECT_EQ(accepted.submitted_at, StepId{22});
  EXPECT_EQ(
      host_.forwarded,
      (std::vector<Forwarded>{OrderSubmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{22}, std::nullopt}}));
}

/// @brief The device reports its part of the players' end in the order of the Domain Application
TEST_F(PhoneCompositionTest, ReportsSubmissionRecordAfterItsOutcome) {
  // Given: the game started, and only what follows is observed
  startGame();
  players_.clear();

  // When: the player submits in step 3
  phone_.submit(Point{3, 4}, atStep(3, milliseconds{100}));

  // Then: the view moved by the opportunity of step 1, then the outcome and the submission record, followed by the
  // view with the selection
  EXPECT_EQ(players_.calls,
            (std::vector<std::string>{
                "selectionViewUpdated", "submissionOutcome", "orderSubmitted", "selectionViewUpdated"}));
  EXPECT_EQ(players_.submitted,
            (std::vector<OrderSubmitted>{
                OrderSubmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{3}, std::nullopt}}));
}

/// @brief A call from within a report waits for the report and its forwarding, so the host sees the device's order
TEST(PhoneComposition, TakesCallDuringReportAsNextInput) {
  // Given: a device whose player's side submits again on its first outcome, and the game started
  SubmittingOnFirstOutcome players;
  RecordingHost host;
  PhoneComposition phone{PLAYER_A, players, host};
  players.phone = &phone;
  phone.gameStarted(GameStarted{ROUND, T0, std::nullopt, {}});

  // When: the player submits
  phone.submit(Point{3, 4}, atStep(0, milliseconds{100}));

  // Then: after the start's views, the first submission is reported and forwarded completely before the second one
  EXPECT_EQ(players.calls,
            (std::vector<std::string>{"selectionViewUpdated",
                                      "foodViewUpdated",
                                      "submissionOutcome",
                                      "orderSubmitted",
                                      "selectionViewUpdated",
                                      "submissionOutcome",
                                      "orderSubmitted",
                                      "selectionViewUpdated"}));
  EXPECT_EQ(host.forwarded,
            (std::vector<Forwarded>{
                OrderSubmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{0}, std::nullopt},
                OrderSubmitted{ROUND, OrderNumber{2}, PLAYER_A, Point{8, 1}, StepId{0}, OrderNumber{1}}}));
}

/// @brief A device clock running behind the host's may read a time before the game started
TEST_F(PhoneCompositionTest, SelectsSubmissionBeforeGameStartTimeInStepZero) {
  // Given: the game started
  startGame();

  // When: the player submits at a host time before the game started
  phone_.submit(Point{3, 4}, T0 - milliseconds{50});

  // Then: it is accepted in step 0
  ASSERT_EQ(players_.submissions.size(), 1U);
  EXPECT_EQ(std::get<SubmissionAccepted>(players_.submissions.front()).submitted_at, StepId{0});
}

/// @brief The timer may fire late; an opportunity whose time came before the submission still takes place first
TEST_F(PhoneCompositionTest, TransmitsAtDueOpportunityBeforeLaterSubmission) {
  // Given: the game started, and the player submitted in step 0
  startGame();
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));

  // When: the player submits again just after the opportunity of step 1, before its timer fired
  phone_.submit(Point{8, 1}, atStep(1, milliseconds{1}));

  // Then: the first order is transmitted at step 1 before the second one is selected, which replaces nothing
  EXPECT_EQ(host_.forwarded,
            (std::vector<Forwarded>{
                OrderSubmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{0}, std::nullopt},
                OrderTransmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{0}, StepId{1}, std::nullopt},
                OrderSubmitted{ROUND, OrderNumber{2}, PLAYER_A, Point{8, 1}, StepId{1}, std::nullopt}}));
}

TEST_F(PhoneCompositionTest, RejectsSubmissionAfterConclusion) {
  // Given: the game started and concluded
  startGame();
  phone_.concluded(round_authority::RoundConcluded{ROUND, round_authority::Result{std::nullopt}});

  // When: the player submits
  phone_.submit(Point{3, 4}, atStep(5));

  // Then: it is rejected, and nothing is forwarded
  ASSERT_EQ(players_.submissions.size(), 1U);
  EXPECT_EQ(std::get<SubmissionRejected>(players_.submissions.front()).reason, SubmissionRejectionReason::CONCLUDED);
  EXPECT_TRUE(host_.forwarded.empty());
}

/// @section PhoneComposition::transmitAtDueOpportunities

TEST_F(PhoneCompositionTest, TransmitsSelectionAtItsOpportunity) {
  // Given: the game started, and the player submitted in step 0
  startGame();
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));

  // When: the time of the opportunity of step 1 comes
  phone_.transmitAtDueOpportunities(atStep(1));

  // Then: the order is transmitted at step 1
  EXPECT_EQ(
      host_.forwarded.back(),
      (Forwarded{OrderTransmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{0}, StepId{1}, std::nullopt}}));
}

/// @brief The device reports its part of the players' end: the transmission is made here, not on the host
TEST_F(PhoneCompositionTest, ReportsTransmissionRecord) {
  // Given: the game started, the player submitted in step 0, and only what follows is observed
  startGame();
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));
  players_.clear();

  // When: the time of the opportunity of step 1 comes
  phone_.transmitAtDueOpportunities(atStep(1));

  // Then: the transmission record is reported, followed by the selection view
  EXPECT_EQ(players_.calls, (std::vector<std::string>{"orderTransmitted", "selectionViewUpdated"}));
  EXPECT_EQ(players_.transmitted,
            (std::vector<OrderTransmitted>{
                OrderTransmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{0}, StepId{1}, std::nullopt}}));
}

TEST_F(PhoneCompositionTest, TransmitsNothingBeforeOpportunity) {
  // Given: the game started, and the player submitted in step 0
  startGame();
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));

  // When: the time just before the opportunity of step 1 comes
  phone_.transmitAtDueOpportunities(atStep(1, milliseconds{-1}));

  // Then: only the submission was forwarded
  EXPECT_EQ(host_.forwarded.size(), 1u);
}

/// @brief A submission in an opportunity's step comes after that opportunity
TEST_F(PhoneCompositionTest, KeepsSubmissionAtOpportunityTimeForLaterOpportunity) {
  // Given: the game started, and the player submitted exactly at the time of the opportunity of step 1
  startGame();
  phone_.submit(Point{3, 4}, atStep(1));

  // When: the timer of that opportunity fires
  phone_.transmitAtDueOpportunities(atStep(1));

  // Then: nothing is transmitted, the selection waits for a later opportunity
  EXPECT_EQ(host_.forwarded.size(), 1u);
}

/// @brief A held-up device must not give its order a later transmission step than the opportunity that sent it
TEST_F(PhoneCompositionTest, TransmitsAtEachMissedOpportunityWithItsOwnStep) {
  // Given: the game started, and the player submitted in step 0
  startGame();
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));

  // When: the device is held up until after the opportunity of step 21
  phone_.transmitAtDueOpportunities(atStep(30));

  // Then: the order is transmitted once, at the opportunity of step 1
  EXPECT_EQ(host_.forwarded,
            (std::vector<Forwarded>{
                OrderSubmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{0}, std::nullopt},
                OrderTransmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{0}, StepId{1}, std::nullopt}}));
}

/// @brief Catching up after a stall still lets a selection wait for the opportunity of its submission
TEST_F(PhoneCompositionTest, TransmitsHeldUpSelectionAtOpportunityOfItsSubmission) {
  // Given: the game started, and the player submitted exactly at the time of the opportunity of step 1
  startGame();
  phone_.submit(Point{3, 4}, atStep(1));

  // When: the device is held up until after the opportunity of step 21
  phone_.transmitAtDueOpportunities(atStep(30));

  // Then: the order is transmitted once, at the opportunity of step 21
  EXPECT_EQ(host_.forwarded,
            (std::vector<Forwarded>{
                OrderSubmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{1}, std::nullopt},
                OrderTransmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{1}, StepId{21}, std::nullopt}}));
}

TEST_F(PhoneCompositionTest, TakesPlaceAtEachOpportunityOnce) {
  // Given: the game started, the opportunity of step 1 took place, and the player then submitted in step 1
  startGame();
  phone_.transmitAtDueOpportunities(atStep(1));
  phone_.submit(Point{3, 4}, atStep(1, milliseconds{50}));

  // When: the timer of that opportunity fires again
  phone_.transmitAtDueOpportunities(atStep(1, milliseconds{100}));

  // Then: nothing is transmitted, the selection waits for the next opportunity
  EXPECT_EQ(host_.forwarded.size(), 1u);
}

TEST_F(PhoneCompositionTest, TransmitsNothingAfterConclusion) {
  // Given: the game started, the player submitted in step 0, and the game concluded
  startGame();
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));
  phone_.concluded(round_authority::RoundConcluded{ROUND, round_authority::Result{std::nullopt}});

  // When: the time of the opportunity of step 1 comes
  phone_.transmitAtDueOpportunities(atStep(1));

  // Then: only the submission was forwarded
  EXPECT_EQ(host_.forwarded.size(), 1u);
}

/// @section PhoneComposition::concluded

/// @brief The players learn the conclusion on their devices, which hear of it from the host
TEST_F(PhoneCompositionTest, ReportsConclusionOnce) {
  // Given: the game started, and only what follows is observed
  startGame();
  players_.clear();
  const round_authority::RoundConcluded concluded{ROUND, round_authority::Result{PlayerId{PLAYER_A}}};

  // When: the host reports the conclusion twice
  phone_.concluded(concluded);
  phone_.concluded(concluded);

  // Then: the player's side learns it once
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"concluded"}));
  EXPECT_EQ(players_.conclusions.front().result.winner, PLAYER_A);
}

TEST_F(PhoneCompositionTest, ReportsNoConclusionOfGameNotStarted) {
  // When: the host reports a conclusion before the device learned of a start
  phone_.concluded(round_authority::RoundConcluded{ROUND, round_authority::Result{std::nullopt}});

  // Then: the player's side learns nothing
  EXPECT_TRUE(players_.calls.empty());
}

/// @section PhoneComposition::start

/// @brief Whether a start is admitted is the host's answer, so the device only forwards it
TEST_F(PhoneCompositionTest, ForwardsStartToHost) {
  // When: the player starts the game
  phone_.start(game_boundary::Start{PLAYER_A, ROUND});

  // Then: the start is forwarded to the host, and the player's side learns nothing yet
  ASSERT_EQ(host_.starts.size(), 1U);
  EXPECT_EQ(host_.starts.front().player, PLAYER_A);
  EXPECT_TRUE(players_.calls.empty());
}

/// @section PhoneComposition::startRejected

TEST_F(PhoneCompositionTest, ReportsRejectedStartToPlayersSide) {
  // When: the host tells the device that its player's start was rejected
  phone_.startRejected(game_boundary::StartRejected{PLAYER_A, game_boundary::StartRejectionReason::ALREADY_STARTED});

  // Then: the player's side learns of it
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"startRejected"}));
  EXPECT_EQ(players_.start_rejections.front().reason, game_boundary::StartRejectionReason::ALREADY_STARTED);
}

/// @section PhoneComposition::gameStarted

TEST_F(PhoneCompositionTest, PlaysOnlyFirstGameStarted) {
  // Given: the game started
  startGame();

  // When: the host reports another game start, and the player submits
  phone_.gameStarted(GameStarted{RoundId{2}, T0 + milliseconds{5000}, std::nullopt, {}});
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));

  // Then: the submission belongs to the first round and its timeline
  EXPECT_EQ(
      host_.forwarded,
      (std::vector<Forwarded>{OrderSubmitted{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}, StepId{0}, std::nullopt}}));
}

/// @brief The host tells the first prospect with the start, so the device shows one from the start on
TEST_F(PhoneCompositionTest, ReportsProspectToldWithStart) {
  // When: the host starts the game with the player's prospect from step 0 on
  phone_.gameStarted(GameStarted{ROUND, T0, HandoverProspectView{PLAYER_A, StepId{0}, HandoverProspect::NONE}, {}});

  // Then: the player's side is shown the first view of the selection, that prospect and the food view
  ASSERT_EQ(players_.calls,
            (std::vector<std::string>{"selectionViewUpdated", "handoverProspectUpdated", "foodViewUpdated"}));
  EXPECT_EQ(players_.prospect_views,
            (std::vector<HandoverProspectView>{{PLAYER_A, StepId{0}, HandoverProspect::NONE}}));
}

/// @section PhoneComposition::handoverProspectUpdated

/// @brief Before the game the device has no prospect to show, as at the Domain Application's players' end
TEST_F(PhoneCompositionTest, ReportsNoProspectBeforeGameStarted) {
  // When: the host tells a prospect before the device learned of the start
  phone_.handoverProspectUpdated(HandoverProspectView{PLAYER_A, StepId{0}, HandoverProspect::NONE});

  // Then: nothing is reported
  EXPECT_TRUE(players_.calls.empty());
}

/// @brief The prospect is the host's answer, from the step it names on, whenever it arrives
TEST_F(PhoneCompositionTest, ReportsToldProspectWithStepItHoldsFrom) {
  // Given: the game started, and only what follows is observed
  startGame();
  players_.clear();

  // When: the host tells that a successor chosen from step 6 on hands over
  phone_.handoverProspectUpdated(HandoverProspectView{PLAYER_A, StepId{6}, HandoverProspect::CHOOSE_NOW});

  // Then: the player's side is shown that prospect from step 6 on
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"handoverProspectUpdated"}));
  EXPECT_EQ(players_.prospect_views,
            (std::vector<HandoverProspectView>{{PLAYER_A, StepId{6}, HandoverProspect::CHOOSE_NOW}}));
}

/// @section PhoneComposition::foodViewUpdated

/// @brief The host tells the first food view with the start, so the device shows the food by id from the start on
TEST_F(PhoneCompositionTest, ReportsFoodViewToldWithStart) {
  // When: the host starts the game with food at (3,4) holding 0
  phone_.gameStarted(GameStarted{ROUND, T0, std::nullopt, FoodView{{{FoodId{0}, Point{3, 4}}}}});

  // Then: the player's side is shown that food view
  EXPECT_EQ(players_.food_views, (std::vector<FoodView>{{{{FoodId{0}, Point{3, 4}}}}}));
}

/// @brief Before the game the device has no food to show, as at the Domain Application's players' end
TEST_F(PhoneCompositionTest, ReportsNoFoodViewBeforeGameStarted) {
  // When: the host tells a food view before the device learned of the start
  phone_.foodViewUpdated(FoodView{{{FoodId{0}, Point{3, 4}}}});

  // Then: nothing is reported
  EXPECT_TRUE(players_.calls.empty());
}

TEST_F(PhoneCompositionTest, ReportsToldFoodView) {
  // Given: the game started, and only what follows is observed
  startGame();
  players_.clear();

  // When: the host tells that food at (5,6) holds 2
  phone_.foodViewUpdated(FoodView{{{FoodId{2}, Point{5, 6}}}});

  // Then: the player's side is shown that food view
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"foodViewUpdated"}));
  EXPECT_EQ(players_.food_views, (std::vector<FoodView>{{{{FoodId{2}, Point{5, 6}}}}}));
}

/// @brief The food of the concluding step reaches the device after the conclusion, as the Domain Application reports
/// it after the conclusion
TEST_F(PhoneCompositionTest, ReportsFoodViewToldAfterConclusion) {
  // Given: the game started and concluded, and only what follows is observed
  startGame();
  phone_.concluded(round_authority::RoundConcluded{ROUND, round_authority::Result{std::nullopt}});
  players_.clear();

  // When: the host tells that food at (5,6) holds 2
  phone_.foodViewUpdated(FoodView{{{FoodId{2}, Point{5, 6}}}});

  // Then: the player's side is shown that food view
  EXPECT_EQ(players_.food_views, (std::vector<FoodView>{{{{FoodId{2}, Point{5, 6}}}}}));
}

/// @section PhoneComposition::transmitAtDueOpportunities, PhoneComposition::submit and PhoneComposition::concluded
/// @subsection selection views
///
/// The device shows the view of its player's selection with the start and whenever its selection or opportunity
/// changes, until the conclusion.

/// @brief The device shows a view from the start on, as the Domain Application's players' end does
TEST_F(PhoneCompositionTest, ReportsSelectionViewWithStart) {
  // When: the host starts the game
  startGame();

  // Then: the view shows no selection from step 0 on, the opportunity in step 1 and 200 ms steps, before the food view
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"selectionViewUpdated", "foodViewUpdated"}));
  EXPECT_EQ(players_.selection_view, (SelectionView{PLAYER_A, std::nullopt, StepId{0}, StepId{1}, milliseconds{200}}));
}

/// @brief The opportunity moves at each opportunity's step, whenever the device's timer fires
TEST_F(PhoneCompositionTest, ReportsSelectionViewFromStepOfEachOpportunity) {
  // Given: the game started, and only what follows is observed
  startGame();
  players_.clear();

  // When: the device's timer fires late, halfway through step 22, past the opportunities of steps 1 and 21
  phone_.transmitAtDueOpportunities(atStep(22, milliseconds{100}));

  // Then: the views from step 1 and from step 21 on are shown, the latter with the opportunity in step 40
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"selectionViewUpdated", "selectionViewUpdated"}));
  EXPECT_EQ(players_.selection_view,
            (SelectionView{PLAYER_A, std::nullopt, StepId{21}, StepId{40}, milliseconds{200}}));
}

/// @brief A view holds until its selection or opportunity changes
TEST_F(PhoneCompositionTest, ReportsNoSelectionViewWithoutChange) {
  // Given: the game started and the opportunity of step 1 took place, and only what follows is observed
  startGame();
  phone_.transmitAtDueOpportunities(atStep(1));
  players_.clear();

  // When: the device's timer fires again in step 6, with no opportunity due
  phone_.transmitAtDueOpportunities(atStep(6));

  // Then: nothing is reported
  EXPECT_TRUE(players_.calls.empty());
}

/// @brief The device shows its own selection at once, while the host still learns of it
TEST_F(PhoneCompositionTest, ReportsOwnSelectionInSelectionView) {
  // Given: the game started, and only what follows is observed
  startGame();
  players_.clear();

  // When: the player submits in step 0
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));

  // Then: the outcome and the record are followed by the view with the device's selection from step 0 on
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"submissionOutcome", "orderSubmitted", "selectionViewUpdated"}));
  ASSERT_TRUE(players_.selection_view->selection.has_value());
  EXPECT_EQ(players_.selection_view->selection->order, (Order{ROUND, OrderNumber{1}, PLAYER_A, Point{3, 4}}));
  EXPECT_EQ(players_.selection_view->step, StepId{0});
}

/// @brief An opportunity's transmission ends the selection, which the view then no longer shows
TEST_F(PhoneCompositionTest, ReportsSelectionViewWithoutSelectionAfterItsTransmission) {
  // Given: the game started and the player selected an order in step 0, and only what follows is observed
  startGame();
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));
  players_.clear();

  // When: the opportunity of step 1 comes
  phone_.transmitAtDueOpportunities(atStep(1));

  // Then: the transmission record is followed by the view of step 1 without a selection
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"orderTransmitted", "selectionViewUpdated"}));
  EXPECT_EQ(players_.selection_view->step, StepId{1});
  EXPECT_FALSE(players_.selection_view->selection.has_value());
}

/// @brief The conclusion cancels the selection; the device labels the view with the latest step its clock reached
TEST_F(PhoneCompositionTest, ReportsCancelledSelectionWithConclusion) {
  // Given: the game started and the player selected an order in step 0, and only what follows is observed
  startGame();
  phone_.submit(Point{3, 4}, atStep(0, milliseconds{100}));
  players_.clear();

  // When: the host concludes the game
  phone_.concluded(round_authority::RoundConcluded{ROUND, round_authority::Result{std::nullopt}});

  // Then: the conclusion is followed by the view without a selection from step 0 on
  ASSERT_EQ(players_.calls, (std::vector<std::string>{"concluded", "selectionViewUpdated"}));
  EXPECT_FALSE(players_.selection_view->selection.has_value());
  EXPECT_EQ(players_.selection_view->step, StepId{0});
}

/// @brief After the conclusion no opportunity takes place, so the view no longer moves
TEST_F(PhoneCompositionTest, ReportsNoSelectionViewAfterConclusion) {
  // Given: the game started and the host concluded it, and only what follows is observed
  startGame();
  phone_.concluded(round_authority::RoundConcluded{ROUND, round_authority::Result{std::nullopt}});
  players_.clear();

  // When: the device's timer fires in step 1
  phone_.transmitAtDueOpportunities(atStep(1));

  // Then: nothing is reported
  EXPECT_TRUE(players_.calls.empty());
}

}  // namespace placements
}  // namespace orbital
}  // namespace snake

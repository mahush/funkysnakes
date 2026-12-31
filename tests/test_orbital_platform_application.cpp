#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <stdexcept>
#include <utility>
#include <variant>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "orbital_loopback/platform_application.hpp"
#include "orbital_recording_ends.hpp"

namespace snake {
namespace orbital {
namespace loopback {

namespace placement_link = placements::placement_link;
using game_boundary::SubmissionRejected;
using game_boundary::SubmissionRejectionReason;
using placement_link::GameStarted;
using placement_link::LinkMessage;
using placements::Record;
using std::chrono::milliseconds;

namespace {

constexpr RoundId ROUND{1};
constexpr milliseconds T0{1000};  // Host game clock when the game starts

// The platform's side of the links: keeps what the application sends, in order, and delivers nothing by itself
struct RecordingTransport : LinkTransport {
  void send(const LinkMessage& message) override { sent.push_back(message); }

  std::vector<LinkMessage> sent;
};

// The messages that carry a fact of the given kind, in the order sent
template <typename TFact>
std::vector<LinkMessage> carrying(const std::vector<LinkMessage>& messages) {
  std::vector<LinkMessage> carried;
  std::copy_if(messages.begin(), messages.end(), std::back_inserter(carried), [](const LinkMessage& message) {
    return std::holds_alternative<TFact>(message.message);
  });
  return carried;
}

class PlatformApplicationTest : public ::testing::Test {
 protected:
  PlatformApplicationTest()
      : application_{{PLAYER_A, PLAYER_B},
                     game_boundary::PlayersEndOutboundByPlayer{{PLAYER_A, player_a_}, {PLAYER_B, player_b_}},
                     shared_screen_,
                     transport_,
                     [](int /* min */, int max) { return max; }} {}

  // Player A starts the game, the start reaches the host at T0, and every phone learns of it
  void startGame() {
    startAt(T0);
    deliverSent();
    deliverSent();
  }

  // Let game time pass up to the given host game clock, then the player begins the game
  void startAt(milliseconds host_time, const PlayerId& player = PLAYER_A) {
    elapseTo(host_time);
    application_.start(game_boundary::Start{player, ROUND});
  }

  // Let game time pass up to the given host game clock, then the player submits
  void submitAt(milliseconds host_time, const game_boundary::Submit& submit) {
    elapseTo(host_time);
    application_.submit(submit);
  }

  // Let game time pass up to the given host game clock
  void elapseTo(milliseconds host_time) {
    application_.elapse(game_execution_interface::TimeElapsed{host_time - elapsed_});
    elapsed_ = host_time;
  }

  // Deliver every message sent so far, in the order sent
  void deliverSent() {
    const std::vector<LinkMessage> sent = std::exchange(transport_.sent, {});
    for (const LinkMessage& message : sent) {
      application_.deliver(message);
    }
  }

  RecordingPlayers player_a_;
  RecordingPlayers player_b_;
  RecordingSharedScreen shared_screen_;
  RecordingTransport transport_;
  PlatformApplication application_;
  milliseconds elapsed_{0};  // Game time supplied so far
};

}  // namespace

/// @section PlatformApplication::PlatformApplication

/// @brief A second phone of one player would leave the host holding the links of the first
TEST_F(PlatformApplicationTest, RejectsPlayerGivenTwice) {
  // When/Then: an application with two phones of player A is refused
  EXPECT_THROW((PlatformApplication{{PLAYER_A, PLAYER_A},
                                    game_boundary::PlayersEndOutboundByPlayer{{PLAYER_A, player_a_}},
                                    shared_screen_,
                                    transport_,
                                    [](int /* min */, int max) { return max; }}),
               std::invalid_argument);
}

/// @brief The players with a phone are the players of the game, so a phone of anyone else is refused
TEST_F(PlatformApplicationTest, RejectsPhoneOfPlayerOutsideStartLayout) {
  // When/Then: an application with a phone of player C, who has no snake, is refused
  EXPECT_THROW((PlatformApplication{{PLAYER_A, PLAYER_B, "Player C"},
                                    game_boundary::PlayersEndOutboundByPlayer{
                                        {PLAYER_A, player_a_}, {PLAYER_B, player_b_}, {"Player C", player_b_}},
                                    shared_screen_,
                                    transport_,
                                    [](int /* min */, int max) { return max; }}),
               std::invalid_argument);
}

/// @brief Every player of the game plays on a phone, so a game without one for a player is refused
TEST_F(PlatformApplicationTest, RejectsPlayerOfStartLayoutWithoutPhone) {
  // When/Then: an application with a phone of player A only is refused
  EXPECT_THROW((PlatformApplication{{PLAYER_A},
                                    game_boundary::PlayersEndOutboundByPlayer{{PLAYER_A, player_a_}},
                                    shared_screen_,
                                    transport_,
                                    [](int /* min */, int max) { return max; }}),
               std::invalid_argument);
}

/// @brief A players' side belongs to a player of the game, who plays on a phone
TEST_F(PlatformApplicationTest, RejectsPlayersSideWithoutPhone) {
  // When/Then: an application with phones of A and B and a players' side of C as well is refused
  RecordingPlayers player_c;
  EXPECT_THROW((PlatformApplication{{PLAYER_A, PLAYER_B},
                                    game_boundary::PlayersEndOutboundByPlayer{
                                        {PLAYER_A, player_a_}, {PLAYER_B, player_b_}, {"Player C", player_c}},
                                    shared_screen_,
                                    transport_,
                                    [](int /* min */, int max) { return max; }}),
               std::invalid_argument);
}

/// @brief A phone reports to its player's side, so it cannot exist without one
TEST_F(PlatformApplicationTest, RejectsPhoneWithoutPlayersSide) {
  // When/Then: an application whose phone of player B has no players' side is refused
  EXPECT_THROW((PlatformApplication{{PLAYER_A, PLAYER_B},
                                    game_boundary::PlayersEndOutboundByPlayer{{PLAYER_A, player_a_}},
                                    shared_screen_,
                                    transport_,
                                    [](int /* min */, int max) { return max; }}),
               std::invalid_argument);
}

/// @section PlatformApplication::start

/// @brief A player starts the game on their phone, and the host learns of it only over the link
TEST_F(PlatformApplicationTest, SendsStartToHostOverLink) {
  // When: player B starts the game
  startAt(T0, PLAYER_B);

  // Then: one message from B's phone carries the start to the host, and the shared screen shows nothing yet
  ASSERT_EQ(transport_.sent.size(), 1U);
  EXPECT_EQ(transport_.sent[0].phone, PLAYER_B);
  EXPECT_EQ(transport_.sent[0].direction, LinkMessage::Direction::TO_HOST);
  EXPECT_EQ(std::get<game_boundary::Start>(transport_.sent[0].message).player, PLAYER_B);
  EXPECT_TRUE(shared_screen_.calls.empty());
}

/// @brief The game starts when the host starts it, so its steps are timed from the start's arrival, not from the tap
TEST_F(PlatformApplicationTest, StartsGameWhenStartReachesHost) {
  // Given: player A started the game at T0
  startAt(T0);

  // When: the start reaches the host 30 ms later
  elapseTo(T0 + milliseconds{30});
  deliverSent();

  // Then: one message to each phone carries the start, at the host game clock of its arrival
  const std::vector<LinkMessage> starts = carrying<GameStarted>(transport_.sent);
  ASSERT_EQ(starts.size(), 2U);
  EXPECT_EQ(starts[0].phone, PLAYER_A);
  EXPECT_EQ(starts[0].direction, LinkMessage::Direction::TO_PHONE);
  EXPECT_EQ(std::get<GameStarted>(starts[0].message).t0, T0 + milliseconds{30});
  EXPECT_EQ(starts[1].phone, PLAYER_B);
  EXPECT_EQ(starts[1].direction, LinkMessage::Direction::TO_PHONE);
  EXPECT_EQ(std::get<GameStarted>(starts[1].message).t0, T0 + milliseconds{30});
}

/// @brief A rejected start is its player's outcome, which reaches the player's side over the link to its phone
TEST_F(PlatformApplicationTest, ReportsRejectedStartAtStartingPlayersPhone) {
  // Given: the game started, and only what follows is observed
  startGame();
  shared_screen_.clear();

  // When: player B starts a game, the start reaches the host, and the host's answer reaches B's phone
  startAt(T0 + milliseconds{100}, PLAYER_B);
  deliverSent();
  deliverSent();

  // Then: B's side learns that the start was rejected, and A's side learns nothing of it
  ASSERT_EQ(player_b_.start_rejections.size(), 1U);
  EXPECT_EQ(player_b_.start_rejections.front().player, PLAYER_B);
  EXPECT_TRUE(player_a_.start_rejections.empty());
}

/// @brief A player without a phone is no player of the game
TEST_F(PlatformApplicationTest, RefusesStartOfPlayerWithoutPhone) {
  // When/Then: a player without a phone starts a game, and the call is refused
  EXPECT_THROW(application_.start(game_boundary::Start{PlayerId{"Player C"}, ROUND}), std::invalid_argument);
}

/// @section PlatformApplication::submit

/// @brief A phone admits by the phase its link told it of, not by the host's
TEST_F(PlatformApplicationTest, RejectsSubmissionOnPhoneNotYetToldOfStart) {
  // Given: A's start reached the host, which started the game, and the game's start has not reached the phones
  startAt(T0);
  deliverSent();

  // When: player A submits
  submitAt(T0 + milliseconds{100}, game_boundary::Submit{PLAYER_A, Point{3, 4}});

  // Then: the submission is rejected as before the start, and nothing was sent to the host
  ASSERT_EQ(player_a_.submissions.size(), 1U);
  EXPECT_EQ(std::get<SubmissionRejected>(player_a_.submissions.front()).reason, SubmissionRejectionReason::NOT_STARTED);
  EXPECT_TRUE(std::none_of(transport_.sent.begin(), transport_.sent.end(), [](const LinkMessage& message) {
    return message.direction == LinkMessage::Direction::TO_HOST;
  }));
}

/// @brief A player without a phone is no player of the game
TEST_F(PlatformApplicationTest, RefusesSubmissionOfPlayerWithoutPhone) {
  // Given: the game started
  startGame();

  // When/Then: a player without a phone submits, and the call is refused
  EXPECT_THROW(submitAt(T0 + milliseconds{100}, game_boundary::Submit{PlayerId{"Player C"}, Point{3, 4}}),
               std::invalid_argument);
}

TEST_F(PlatformApplicationTest, SendsSubmissionRecordToHost) {
  // Given: the game started
  startGame();

  // When: player A submits
  submitAt(T0 + milliseconds{100}, game_boundary::Submit{PLAYER_A, Point{3, 4}});

  // Then: A's phone sends the submission record to the host
  ASSERT_EQ(transport_.sent.size(), 1U);
  EXPECT_EQ(transport_.sent.front().phone, PLAYER_A);
  EXPECT_EQ(transport_.sent.front().direction, LinkMessage::Direction::TO_HOST);
  EXPECT_EQ(std::get<OrderSubmitted>(transport_.sent.front().message).target, (Point{3, 4}));
}

/// @section PlatformApplication::elapse

/// @brief Time passing moves the host game clock; the platform's step loop runs the steps
TEST_F(PlatformApplicationTest, RunsNoStepOnElapse) {
  // Given: the game started, and only what follows is observed
  startGame();
  shared_screen_.clear();

  // When: a step interval of game time passes
  application_.elapse(game_execution_interface::TimeElapsed{pacing_policy::STEP_INTERVAL});

  // Then: the shared screen shows nothing
  EXPECT_TRUE(shared_screen_.calls.empty());
}

TEST_F(PlatformApplicationTest, RefusesNegativeElapsedTime) {
  // When/Then: negative game time passes, and the call is refused
  EXPECT_THROW(application_.elapse(game_execution_interface::TimeElapsed{milliseconds{-1}}), std::invalid_argument);
}

/// @section PlatformApplication::deliver

/// @brief The host shows a selection once the phone's record reached it
TEST_F(PlatformApplicationTest, ShowsSelectionOnceItsRecordReachesHost) {
  // Given: the game started, and player A submitted
  startGame();
  submitAt(T0 + milliseconds{100}, game_boundary::Submit{PLAYER_A, Point{3, 4}});

  // When: the submission record reaches the host
  deliverSent();

  // Then: the host's views show A's selection
  ASSERT_TRUE(shared_screen_.views.has_value());
  EXPECT_EQ(shared_screen_.views->selections.selections.count(PLAYER_A), 1U);
}

/// @brief The host receives a transmission only over the phone's link
TEST_F(PlatformApplicationTest, ReceivesTransmissionRecordThatReachesHost) {
  // Given: the game started, player A's submission reached the host, and A's phone transmitted it at step 1
  startGame();
  submitAt(T0 + milliseconds{100}, game_boundary::Submit{PLAYER_A, Point{3, 4}});
  deliverSent();
  application_.transmitAtDueOpportunities(PLAYER_A, T0 + pacing_policy::timeOfStep(StepId{1}));

  // When: the transmission record reaches the host
  deliverSent();

  // Then: the host records A's transmission as received
  const Record& record = application_.record();
  ASSERT_EQ(record.receipts.size(), 1U);
  EXPECT_EQ(record.receipts.front().transmitted.player, PLAYER_A);
  EXPECT_FALSE(record.receipts.front().rejection.has_value());
}

/// @brief A phone admits by the phase its own link told it of, so the conclusion closes only the phone it reached
TEST_F(PlatformApplicationTest, ClosesOnlyThePhoneTheConclusionReaches) {
  // Given: the game started and the host concluded it at the time limit, with the conclusions still in flight
  startGame();
  application_.runDueSteps(T0 + pacing_policy::ROUND_TIME_LIMIT);
  const std::vector<LinkMessage> conclusions = carrying<round_authority::RoundConcluded>(transport_.sent);
  transport_.sent.clear();
  const auto to_b = std::find_if(
      conclusions.begin(), conclusions.end(), [](const LinkMessage& message) { return message.phone == PLAYER_B; });
  ASSERT_NE(to_b, conclusions.end());
  player_a_.clear();
  player_b_.clear();

  // When: the conclusion reaches player B's phone only, then both players submit
  application_.deliver(*to_b);
  submitAt(T0 + pacing_policy::ROUND_TIME_LIMIT + milliseconds{100}, game_boundary::Submit{PLAYER_A, Point{3, 4}});
  submitAt(T0 + pacing_policy::ROUND_TIME_LIMIT + milliseconds{100}, game_boundary::Submit{PLAYER_B, Point{5, 6}});

  // Then: A's phone, not yet told, admits the submission, B's phone rejects it as concluded
  ASSERT_EQ(player_a_.submissions.size(), 1U);
  EXPECT_TRUE(std::holds_alternative<game_boundary::SubmissionAccepted>(player_a_.submissions.front()));
  ASSERT_EQ(player_b_.submissions.size(), 1U);
  EXPECT_EQ(std::get<SubmissionRejected>(player_b_.submissions.front()).reason, SubmissionRejectionReason::CONCLUDED);
}

/// @section PlatformApplication::transmitAtDueOpportunities

TEST_F(PlatformApplicationTest, SendsTransmissionRecordToHostAtOpportunity) {
  // Given: the game started, player A submitted in step 0, and only what follows is observed
  startGame();
  submitAt(T0 + milliseconds{100}, game_boundary::Submit{PLAYER_A, Point{3, 4}});
  transport_.sent.clear();
  player_a_.clear();

  // When: the time of the opportunity of step 1 comes on A's phone
  application_.transmitAtDueOpportunities(PLAYER_A, T0 + pacing_policy::timeOfStep(StepId{1}));

  // Then: A's phone reports the transmission record and sends it to the host
  ASSERT_EQ(player_a_.transmitted.size(), 1U);
  EXPECT_EQ(player_a_.transmitted.front().transmitted_at, StepId{1});
  ASSERT_EQ(transport_.sent.size(), 1U);
  EXPECT_EQ(transport_.sent.front().direction, LinkMessage::Direction::TO_HOST);
  EXPECT_EQ(std::get<OrderTransmitted>(transport_.sent.front().message).transmitted_at, StepId{1});
}

/// @section PlatformApplication::runDueSteps

TEST_F(PlatformApplicationTest, ReportsStepsDueByHostTime) {
  // Given: the game started
  startGame();

  // When: the host time reaches the time of step 2
  application_.runDueSteps(T0 + pacing_policy::timeOfStep(StepId{2}));

  // Then: the host shows steps 1 and 2
  ASSERT_EQ(shared_screen_.steps.size(), 2U);
  EXPECT_EQ(shared_screen_.steps[0].step, StepId{1});
  EXPECT_EQ(shared_screen_.steps[1].step, StepId{2});
}

/// @brief The phones learn of the conclusion only over their links
TEST_F(PlatformApplicationTest, SendsConclusionToEveryPhone) {
  // Given: the game started
  startGame();

  // When: the host time reaches the time limit
  application_.runDueSteps(T0 + pacing_policy::ROUND_TIME_LIMIT);

  // Then: one message to each phone carries the conclusion
  const std::vector<LinkMessage> conclusions = carrying<round_authority::RoundConcluded>(transport_.sent);
  ASSERT_EQ(conclusions.size(), 2U);
  EXPECT_EQ(conclusions[0].phone, PLAYER_A);
  EXPECT_EQ(conclusions[0].direction, LinkMessage::Direction::TO_PHONE);
  EXPECT_EQ(conclusions[1].phone, PLAYER_B);
  EXPECT_EQ(conclusions[1].direction, LinkMessage::Direction::TO_PHONE);
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

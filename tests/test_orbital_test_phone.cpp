// Tests for the C++ test phone against the WebSocket host over real sockets.

#include <gtest/gtest.h>

#include <chrono>

#include "domain/orbital/transmission_schedule_policy.hpp"
#include "orbital_recording_ends.hpp"
#include "orbital_websocket/real_time_wait.hpp"
#include "orbital_websocket/test_phone.hpp"
#include "orbital_websocket/websocket_host.hpp"

namespace snake {
namespace orbital {
namespace websocket {

namespace {

constexpr RoundId ROUND{1};

// A tap that a busy machine makes miss the first opportunity is sent at this one
constexpr StepId SECOND_OPPORTUNITY =
    transmission_schedule_policy::nextOpportunityAfter(transmission_schedule_policy::FIRST_OPPORTUNITY);

/**
 * @brief A host with a phone for each player, all connected, which play up to the second opportunity at most
 */
class TestPhoneTest : public ::testing::Test {
 protected:
  TestPhoneTest()
      : clock_{std::chrono::steady_clock::now()},
        host_{shared_screen_,
              {PLAYER_A, PLAYER_B},
              [](int /* min */, int max) { return max; },
              clock_,
              ListenEndpoint{},
              std::nullopt,
              SECOND_OPPORTUNITY},
        phone_a_{PLAYER_A, player_a_, host_.port(), clock_, SECOND_OPPORTUNITY},
        phone_b_{PLAYER_B, player_b_, host_.port(), clock_, SECOND_OPPORTUNITY} {
    EXPECT_TRUE(
        comesTrue([this] { return host_.everyPhoneConnected() && phone_a_.connected() && phone_b_.connected(); }));
  }

  // End everything, so that what the ends recorded may be read
  void stop() {
    phone_a_.stop();
    phone_b_.stop();
    host_.stop();
  }

  const GameClock clock_;
  RecordingSharedScreen shared_screen_;
  RecordingPlayers player_a_;
  RecordingPlayers player_b_;
  WebSocketHost host_;
  TestPhone phone_a_;
  TestPhone phone_b_;
};

}  // namespace

/// @section TestPhone::start

TEST_F(TestPhoneTest, LearnsOfStartAnotherPhoneMade) {
  // When: Player A starts the game, and Player B's phone heard from the host
  phone_a_.start(ROUND);
  ASSERT_TRUE(comesTrue([this] { return !phone_b_.linkLog().received.empty(); }));
  stop();

  // Then: Player B was shown the food the game started with
  EXPECT_EQ(player_b_.food_views.size(), 1U);
}

TEST_F(TestPhoneTest, TellsPlayerOfRejectedStart) {
  // Given: Player A started the game
  phone_a_.start(ROUND);
  ASSERT_TRUE(comesTrue([this] { return host_.startedAt().has_value(); }));

  // When: Player B starts it too, and hears of the first start and of the rejection
  phone_b_.start(ROUND);
  ASSERT_TRUE(comesTrue([this] { return phone_b_.linkLog().received.size() >= 2U; }));
  stop();

  // Then: Player B was told that the start was rejected
  EXPECT_EQ(player_b_.start_rejections.size(), 1U);
}

/// @section TestPhone::tap

TEST_F(TestPhoneTest, SendsTapAtNextOpportunity) {
  // Given: the game started and Player A's phone knows
  phone_a_.start(ROUND);
  ASSERT_TRUE(comesTrue([this] { return !phone_a_.linkLog().received.empty(); }));

  // When: Player A taps, and the host received the order and what was sent of it
  phone_a_.tap(Point{3, 4});
  ASSERT_TRUE(comesTrue([this] { return host_.linkLogs().at(PLAYER_A).received.size() == 3U; }));
  stop();

  // Then: the shared screen was shown its transmission
  ASSERT_EQ(shared_screen_.transmitted.size(), 1U);
  EXPECT_EQ(shared_screen_.transmitted.front().target, (Point{3, 4}));
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

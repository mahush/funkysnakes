// Tests for the link client against the WebSocket host over real sockets. The test runs the client's io_context itself.

#include <gtest/gtest.h>

#include <asio.hpp>
#include <chrono>
#include <optional>
#include <string>

#include "orbital_recording_ends.hpp"
#include "orbital_websocket/link_client.hpp"
#include "orbital_websocket/real_time_wait.hpp"
#include "orbital_websocket/websocket_host.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using game_boundary::Start;

namespace {

constexpr RoundId ROUND{1};

/**
 * @brief A host and Player A's link client, connected to it
 */
class LinkClientTest : public ::testing::Test {
 protected:
  LinkClientTest()
      : clock_{std::chrono::steady_clock::now()},
        host_{shared_screen_,
              {PLAYER_A},
              [](int /* min */, int max) { return max; },
              clock_,
              ListenEndpoint{},
              std::nullopt,
              StepId{1}},
        work_{asio::make_work_guard(io_context_)},
        client_{io_context_, clock_, host_.port(), PLAYER_A, [](const HostToPhoneMessage& /* message */) {}} {
    EXPECT_TRUE(comesTrue([this] {
      io_context_.poll();
      return client_.connected();
    }));
  }

  const GameClock clock_;
  RecordingSharedScreen shared_screen_;
  WebSocketHost host_;
  asio::io_context io_context_;
  asio::executor_work_guard<asio::io_context::executor_type> work_;  // Keeps the io_context from stopping when idle
  LinkClient client_;
};

}  // namespace

/// @section LinkClient::stop

TEST_F(LinkClientTest, StopsWithoutFailingLink) {
  // When: the client ends the connection, and what followed from that was handled
  client_.stop();
  io_context_.poll();

  // Then: the link did not fail
  EXPECT_EQ(client_.log().failure, std::nullopt);
}

/// @section LinkClient::send

TEST_F(LinkClientTest, FailsLinkWhenMessageCannotBeSent) {
  // Given: the connection ended
  client_.stop();
  io_context_.poll();

  // When: the client sends a start
  client_.send(Start{PLAYER_A, ROUND});

  // Then: the link failed for that reason, and the log shows the message that was lost
  EXPECT_EQ(client_.log().failure, "the WebSocket library refused a message to send, as it does without a connection");
  EXPECT_EQ(client_.log().sent.size(), 1U);
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

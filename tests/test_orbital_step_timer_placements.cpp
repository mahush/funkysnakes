// Tests that the step timer drives the placements of a distributed Orbital realization: the host's steps and a phone's
// opportunities. The game clock already reads an hour when a test begins, so every step of a game started at game time
// zero is overdue, and the timer fires without waiting.

#include <gtest/gtest.h>

#include <asio.hpp>
#include <chrono>
#include <optional>

#include "domain/orbital/pacing_policy.hpp"
#include "orbital_placements/host_composition.hpp"
#include "orbital_placements/phone_composition.hpp"
#include "orbital_recording_ends.hpp"
#include "orbital_websocket/step_timer.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using placements::placement_link::GameStarted;
using std::chrono::milliseconds;

namespace {

constexpr RoundId ROUND{1};

GameClock makeClockReadingAnHour() { return GameClock{std::chrono::steady_clock::now() - std::chrono::hours{1}}; }

// The host's end of the link, which takes everything and keeps nothing
struct IgnoringHost : placements::placement_link::PhoneToHost {
  void forward(const game_boundary::Start& /* start */) override {}
  void forward(const OrderSubmitted& /* submitted */) override {}
  void forward(const OrderTransmitted& /* transmitted */) override {}
};

}  // namespace

/// @section StepTimer with HostComposition::runDueSteps

TEST(StepTimerPlacements, RunsHostsStepsToConclusion) {
  // Given: a host whose game started at game time zero, and a timer for its steps
  RecordingSharedScreen shared_screen;
  placements::HostComposition host{shared_screen, {}, [](int /* min */, int max) { return max; }};
  host.start(game_boundary::Start{PLAYER_A, ROUND}, milliseconds{0});
  asio::io_context io_context;
  StepTimer timer{io_context, makeClockReadingAnHour(), [&host](milliseconds now) { host.runDueSteps(now); }};

  // When: the timer runs for as long as it waits for anything
  timer.start(milliseconds{0});
  io_context.run();

  // Then: the game was played to its conclusion
  EXPECT_EQ(shared_screen.conclusions.size(), 1U);
}

/// @section StepTimer with PhoneComposition::transmitAtDueOpportunities

TEST(StepTimerPlacements, TransmitsPhonesSelectionAtItsOpportunity) {
  // Given: a phone whose game started at game time zero and whose player submitted in step 0, and a timer for it
  RecordingPlayers players;
  IgnoringHost host;
  placements::PhoneComposition phone{PLAYER_A, players, host};
  phone.gameStarted(GameStarted{ROUND, milliseconds{0}, std::nullopt, {}});
  phone.submit(Point{3, 4}, milliseconds{100});
  asio::io_context io_context;
  StepTimer timer{
      io_context, makeClockReadingAnHour(), [&phone](milliseconds now) { phone.transmitAtDueOpportunities(now); }};

  // When: the timer runs for as long as it waits for anything
  timer.start(milliseconds{0});
  io_context.run();

  // Then: the selection was transmitted at the opportunity of step 1
  ASSERT_EQ(players.transmitted.size(), 1U);
  EXPECT_EQ(players.transmitted.front().target, (Point{3, 4}));
  EXPECT_EQ(players.transmitted.front().transmitted_at, StepId{1});
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

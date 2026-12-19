// Tests that scripted games played in real time, on a host and two phones connected over WebSocket, keep the Link
// Delivery Guarantee and the Timing Assumption.

#include <gtest/gtest.h>

#include <chrono>
#include <iostream>
#include <string>
#include <vector>

#include "orbital_websocket/real_time_run.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using conformance::Inputs;
using std::chrono::milliseconds;

namespace {

constexpr RoundId ROUND{1};

// A script and what makes it worth playing
struct ScriptedGame {
  std::string name;
  Inputs script;
};

// Every tap comes in the middle of a step, and each script ends in the middle of one.

// Both players replace selections, take food, complete orders and hand over, and the game goes on after the script
ScriptedGame makeEventfulGame() {
  return ScriptedGame{"Eventful",
                      Inputs{ROUND,
                             27,
                             {
                                 {PLAYER_A, Point{23, 7}, milliseconds{500}},
                                 {PLAYER_B, Point{12, 14}, milliseconds{900}},
                                 {PLAYER_A, Point{10, 8}, milliseconds{2100}},
                                 {PLAYER_B, Point{10, 24}, milliseconds{2500}},
                                 {PLAYER_A, Point{24, 0}, milliseconds{4900}},
                                 {PLAYER_B, Point{24, 10}, milliseconds{5300}},
                                 {PLAYER_A, Point{20, 19}, milliseconds{8500}},
                                 {PLAYER_B, Point{24, 10}, milliseconds{8900}},
                             },
                             milliseconds{10100}}};
}

// Both snakes die, so the game concludes at step 25; Player B still taps after that
ScriptedGame makeConcludedGame() {
  return ScriptedGame{"Concluded",
                      Inputs{ROUND,
                             2,
                             {
                                 {PLAYER_A, Point{15, 12}, milliseconds{500}},
                                 {PLAYER_B, Point{16, 6}, milliseconds{900}},
                                 {PLAYER_A, Point{0, 26}, milliseconds{2100}},
                                 {PLAYER_B, Point{0, 2}, milliseconds{2500}},
                                 {PLAYER_A, Point{0, 26}, milliseconds{4900}},
                                 {PLAYER_B, Point{18, 19}, milliseconds{5300}},
                             },
                             milliseconds{6100}}};
}

std::string joinedLines(const std::vector<std::string>& lines) {
  std::string joined;
  for (const std::string& line : lines) {
    joined += line + "\n";
  }
  return joined;
}

}  // namespace

/// @section playInRealTime

class OrbitalRealTimeRuns : public ::testing::TestWithParam<ScriptedGame> {};

TEST_P(OrbitalRealTimeRuns, DeliverEveryMessageInTime) {
  // When: the script is played in real time
  const RealTimeRun run = playInRealTime(GetParam().script);
  std::cout << GetParam().name << ": " << describeMargins(run.diagnosis) << "\n";

  // Then: nothing was lost, reordered or late
  EXPECT_EQ(joinedLines(deliveryViolations(run.diagnosis)), "");
  EXPECT_EQ(joinedLines(timingViolations(run.diagnosis)), "");
}

INSTANTIATE_TEST_SUITE_P(ScriptedGames,
                         OrbitalRealTimeRuns,
                         ::testing::Values(makeEventfulGame(), makeConcludedGame()),
                         [](const ::testing::TestParamInfo<ScriptedGame>& info) { return info.param.name; });

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

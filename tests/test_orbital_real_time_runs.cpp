// Tests that scripted games played in real time, on a host and two phones connected over WebSocket, agree with the
// Domain Application: first that they kept the Link Delivery Guarantee and the Timing Assumption, so that a failure
// names its cause, then that the recorded taps give the same game there.

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "orbital_conformance/comparison.hpp"
#include "orbital_conformance/domain_execution_simulation.hpp"
#include "orbital_websocket/real_time_run.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using conformance::Inputs;
using conformance::Observations;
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

/// @section conformance::simulateDomainExecution, of the scripts

/// @brief Guards the scripts: what the games are meant to cover, they cover
TEST(OrbitalRealTimeScripts, EventfulGameHandsOverAndGoesOn) {
  // When: the Domain Application plays the script
  const Observations observations = conformance::simulateDomainExecution(makeEventfulGame().script);

  // Then: handovers were granted, and the game did not conclude
  std::size_t handovers = 0;
  for (const game_boundary::StepReport& step : observations.shared_screen.steps) {
    handovers += step.handovers.size();
  }
  EXPECT_EQ(handovers, 2U);
  EXPECT_TRUE(observations.shared_screen.conclusions.empty());
}

TEST(OrbitalRealTimeScripts, ConcludedGameEndsBeforeLastTap) {
  // When: the Domain Application plays the script
  const Inputs script = makeConcludedGame().script;
  const Observations observations = conformance::simulateDomainExecution(script);

  // Then: the game concluded in a step before the last tap
  EXPECT_EQ(observations.shared_screen.conclusions.size(), 1U);
  EXPECT_LT(pacing_policy::timeOfStep(observations.shared_screen.steps.back().step), script.taps.back().at);
}

/// @section playInRealTime

class OrbitalRealTimeRuns : public ::testing::TestWithParam<ScriptedGame> {};

TEST_P(OrbitalRealTimeRuns, AgreeWithDomainApplication) {
  // When: the script is played in real time, and the recorded taps in the Domain Application
  const RealTimeRun run = playInRealTime(GetParam().script);
  const Observations reference = conformance::simulateDomainExecution(run.recorded_inputs);
  std::cout << GetParam().name << ": " << describeMargins(run.diagnosis) << "\n";

  // Then: nothing was lost, reordered or late, and the Domain Application plays the same game with the recorded taps
  ASSERT_EQ(joinedLines(deliveryViolations(run.diagnosis)), "");
  ASSERT_EQ(joinedLines(timingViolations(run.diagnosis)), "");
  EXPECT_EQ(joinedLines(conformance::compare(reference, run.observations).divergences), "");
}

INSTANTIATE_TEST_SUITE_P(ScriptedGames,
                         OrbitalRealTimeRuns,
                         ::testing::Values(makeEventfulGame(), makeConcludedGame()),
                         [](const ::testing::TestParamInfo<ScriptedGame>& info) { return info.param.name; });

/// @subsection faults
///
/// A test that passes shows something only if it can fail. Both games last a second and need no taps.

TEST(OrbitalRealTimeFaults, ReportDelayedMessageAsLate) {
  // When: the start of the game takes longer than the transmission window to reach the phones
  Faults faults;
  faults.start_delay = milliseconds{300};
  const RealTimeRun run = playInRealTime(Inputs{ROUND, 1, {}, milliseconds{1100}}, faults);

  // Then: every message arrived in order, and the violation names the late one
  EXPECT_EQ(joinedLines(deliveryViolations(run.diagnosis)), "");
  const std::string violations = joinedLines(timingViolations(run.diagnosis));
  EXPECT_NE(violations.find("broke the Timing Assumption: host to Player "), std::string::npos) << violations;
  EXPECT_NE(violations.find(R"("type":"gameStarted")"), std::string::npos) << violations;
}

TEST(OrbitalRealTimeFaults, ReportHostSteppingAheadOfPhonesAsDivergence) {
  // When: the host's steps run one step ahead of the t0 it gave the phones
  Faults faults;
  faults.step_clock_ahead = pacing_policy::STEP_INTERVAL;
  const RealTimeRun run = playInRealTime(Inputs{ROUND, 1, {}, milliseconds{1100}}, faults);
  const Observations reference = conformance::simulateDomainExecution(run.recorded_inputs);

  // Then: nothing was lost or late, and the game is another than the Domain Application's
  EXPECT_EQ(joinedLines(deliveryViolations(run.diagnosis)), "");
  EXPECT_EQ(joinedLines(timingViolations(run.diagnosis)), "");
  EXPECT_FALSE(conformance::compare(reference, run.observations).agrees());
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

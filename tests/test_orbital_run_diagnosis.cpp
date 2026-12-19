// Tests for the checks a run in real time has to pass before its game is compared with the Domain Application. The
// diagnoses are written by hand, so nothing here depends on real time.

#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <vector>

#include "orbital_websocket/run_diagnosis.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using std::chrono::milliseconds;

namespace {

// A run of one step, started when the game clock read 1000 ms, in which everything came in time
RunDiagnosis makeFlawlessRun() {
  return RunDiagnosis{milliseconds{1000},
                      StepId{1},
                      {},
                      {LinkTraffic{"Player A to host",
                                   {{"first", milliseconds{1100}}, {"second", milliseconds{1200}}},
                                   {{"first", milliseconds{1101}}, {"second", milliseconds{1203}}}}},
                      TimerRecord{"the host's step timer", {{StepId{1}, milliseconds{2}}}},
                      {TimerRecord{"the opportunity timer of Player A", {{StepId{1}, milliseconds{1}}}}},
                      {TapRecord{PLAYER_A, milliseconds{100}, milliseconds{101}, milliseconds{102}}}};
}

}  // namespace

/// @section deliveryViolations

TEST(OrbitalRunDiagnosis, FindsNoDeliveryViolationIfEveryMessageArrivedInOrder) {
  // When: The deliveries of a flawless run are checked
  const std::vector<std::string> violations = deliveryViolations(makeFlawlessRun());

  // Then: There is no violation
  EXPECT_TRUE(violations.empty());
}

TEST(OrbitalRunDiagnosis, ReportsFailedLink) {
  // When: A link failed
  RunDiagnosis diagnosis = makeFlawlessRun();
  diagnosis.link_failures = {"the host's link to Player A failed"};
  const std::vector<std::string> violations = deliveryViolations(diagnosis);

  // Then: The violation is the failure
  EXPECT_EQ(violations, (std::vector<std::string>{"the host's link to Player A failed"}));
}

/// @brief The guarantee by itself lets the last messages be missing, as they may still be on their way
TEST(OrbitalRunDiagnosis, ReportsLastMessageThatNeverArrived) {
  // When: The second of two messages did not arrive
  RunDiagnosis diagnosis = makeFlawlessRun();
  diagnosis.links.front().received.pop_back();
  const std::vector<std::string> violations = deliveryViolations(diagnosis);

  // Then: The violation names the link and the message
  EXPECT_EQ(violations, (std::vector<std::string>{"Player A to host: 1 messages never arrived, the first: second"}));
}

// What a link delivered of the messages "first" and "second", and the violation to report
struct BrokenDelivery {
  std::string name;
  std::vector<LoggedText> received;
  std::string violation;
};

class OrbitalRunDiagnosisBrokenDelivery : public ::testing::TestWithParam<BrokenDelivery> {};

TEST_P(OrbitalRunDiagnosisBrokenDelivery, ReportsFirstMessageOutOfPlace) {
  // When: The link delivered something else than the beginning of what was sent
  RunDiagnosis diagnosis = makeFlawlessRun();
  diagnosis.links.front().received = GetParam().received;
  const std::vector<std::string> violations = deliveryViolations(diagnosis);

  // Then: The violation names the first message out of place
  EXPECT_EQ(violations,
            (std::vector<std::string>{"Player A to host: broke the Link Delivery Guarantee, " + GetParam().violation}));
}

INSTANTIATE_TEST_SUITE_P(
    BrokenDeliveries,
    OrbitalRunDiagnosisBrokenDelivery,
    ::testing::Values(
        BrokenDelivery{"Reordered",
                       {{"second", milliseconds{1201}}, {"first", milliseconds{1202}}},
                       "message 1 received is not message 1 sent: second"},
        BrokenDelivery{
            "FirstLost", {{"second", milliseconds{1201}}}, "message 1 received is not message 1 sent: second"},
        BrokenDelivery{"Repeated",
                       {{"first", milliseconds{1101}}, {"first", milliseconds{1102}}},
                       "message 2 received is not message 2 sent: first"},
        BrokenDelivery{"NeverSent",
                       {{"first", milliseconds{1101}}, {"second", milliseconds{1201}}, {"third", milliseconds{1202}}},
                       "message 3 received is not message 3 sent: third"}),
    [](const ::testing::TestParamInfo<BrokenDelivery>& info) { return info.param.name; });

/// @section timingViolations

TEST(OrbitalRunDiagnosis, FindsNoTimingViolationIfEverythingCameInTime) {
  // When: The timing of a flawless run is checked
  const std::vector<std::string> violations = timingViolations(makeFlawlessRun());

  // Then: There is no violation
  EXPECT_TRUE(violations.empty());
}

TEST(OrbitalRunDiagnosis, ReportsStepThatRanAStepIntervalLate) {
  // When: The host's step 1 ran 200 ms late
  RunDiagnosis diagnosis = makeFlawlessRun();
  diagnosis.host_timer.firings = {{StepId{1}, milliseconds{200}}};
  const std::vector<std::string> violations = timingViolations(diagnosis);

  // Then: The violation says when the step was due and when it ran
  EXPECT_EQ(violations,
            (std::vector<std::string>{"broke the Timing Assumption: the host's step timer fired for step 1 at 400 ms, "
                                      "due at 200 ms"}));
}

TEST(OrbitalRunDiagnosis, ReportsMessageThatArrivedLate) {
  // When: A message took 150 ms, after an opportunity that came 50 ms late: together the transmission window
  RunDiagnosis diagnosis = makeFlawlessRun();
  diagnosis.links.front().received.back().at = milliseconds{1350};
  diagnosis.phone_timers.front().firings = {{StepId{1}, milliseconds{50}}};
  const std::vector<std::string> violations = timingViolations(diagnosis);

  // Then: The violation says when the message was sent, due and received, and how late the opportunity came
  EXPECT_EQ(violations,
            (std::vector<std::string>{"broke the Timing Assumption: Player A to host: sent at 200 ms, due before 350 "
                                      "ms, received at 350 ms: second",
                                      "with it, as both share one limit: the opportunity timer of Player A fired for "
                                      "step 1 at 250 ms, due at 200 ms"}));
}

TEST(OrbitalRunDiagnosis, ReportsTimerThatNeverFiredForLastStep) {
  // When: The run lasted until step 2, but the host's step timer fired for step 1 only
  RunDiagnosis diagnosis = makeFlawlessRun();
  diagnosis.last_step = StepId{2};
  diagnosis.phone_timers.front().firings.push_back({StepId{2}, milliseconds{0}});
  const std::vector<std::string> violations = timingViolations(diagnosis);

  // Then: The violation names the timer and the step
  EXPECT_EQ(violations,
            (std::vector<std::string>{"the host's step timer never fired for the last step 2, due at 400 ms"}));
}

TEST(OrbitalRunDiagnosis, ReportsTapThePhoneReadInALaterStep) {
  // When: A player tapped at the end of step 0, and the phone read the clock in step 1
  RunDiagnosis diagnosis = makeFlawlessRun();
  diagnosis.taps = {TapRecord{PLAYER_A, milliseconds{100}, milliseconds{199}, milliseconds{200}}};
  const std::vector<std::string> violations = timingViolations(diagnosis);

  // Then: The violation gives all three times
  EXPECT_EQ(violations,
            (std::vector<std::string>{"a tap of Player A due at 100 ms came at 199 ms and reached the phone at 200 ms, "
                                      "not all in step 0"}));
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

// Tests for the simulated driver of the loopback realization: what it guarantees of every run, whatever the timing.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <string>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "orbital_loopback/simulated_driver.hpp"

namespace snake {
namespace orbital {
namespace loopback {

using std::chrono::milliseconds;

namespace {

constexpr RoundId ROUND{1};

// Time of a step since the start
milliseconds atStep(int step) { return pacing_policy::timeOfStep(StepId{step}); }

// A whole game with taps on step boundaries, within steps, by both players and replacing selections
Inputs makeWholeGame(unsigned random_seed) {
  return Inputs{ROUND,
                random_seed,
                {
                    {PLAYER_A, Point{12, 8}, atStep(5) + milliseconds{37}},
                    {PLAYER_B, Point{14, 20}, atStep(30)},
                    {PLAYER_A, Point{20, 3}, atStep(45) + milliseconds{120}},
                    {PLAYER_B, Point{2, 2}, atStep(45) + milliseconds{120}},
                    {PLAYER_A, Point{2, 25}, atStep(47) + milliseconds{199}},
                    {PLAYER_A, Point{3, 11}, atStep(61)},
                    {PLAYER_B, Point{25, 25}, atStep(130) + milliseconds{1}},
                    {PLAYER_A, Point{1, 14}, atStep(131) + milliseconds{60}},
                    {PLAYER_B, Point{10, 10}, atStep(590)},
                    {PLAYER_A, Point{5, 5}, atStep(599) + milliseconds{150}},
                }};
}

// Timing within the contract, varied by its variation seed
Timing makeJitter(unsigned variation_seed) {
  Timing timing;
  timing.variation_seed = variation_seed;
  timing.max_timer_lateness = milliseconds{80};
  timing.max_step_lateness = milliseconds{150};
  timing.min_link_delay = milliseconds{0};
  timing.max_link_delay = milliseconds{110};
  return timing;
}

// Timing within the contract, but with a step loop that may call a whole step interval late
Timing makeStepLoopLateByAStep() {
  Timing timing = makeJitter(1);
  timing.max_step_lateness = pacing_policy::STEP_INTERVAL;
  return timing;
}

// Timing within the contract, but with a hook that may override the drawn delays, even if it overrides none
Timing makeOverriddenLinkDelay() {
  Timing timing = makeJitter(1);
  timing.link_delay_fn = [](const LinkMessage&) -> std::optional<milliseconds> { return std::nullopt; };
  return timing;
}

// Timing within the contract, but with a host step loop that reads its clock a millisecond ahead
Timing makeStepClockAhead() {
  Timing timing = makeJitter(1);
  timing.step_clock_ahead = milliseconds{1};
  return timing;
}

// The name of a refused timing, in the order the refusal test lists them
std::string refusedTimingName(const ::testing::TestParamInfo<Timing>& info) {
  const std::vector<std::string> names{"StepLoopLateByAStep", "OverriddenLinkDelay", "StepClockAhead"};
  return names.at(info.index);
}

}  // namespace

/// @section keepsTimingContract

TEST(OrbitalSimulatedLoopback, AdmitsTimingThatDeliversEveryTransmissionBeforeItsStep) {
  // When: lateness and delay stay below a step interval
  const bool keeps = keepsTimingContract(makeWholeGame(1), makeJitter(1));

  // Then: the run keeps the contract
  EXPECT_TRUE(keeps);
}

/// @brief A transmission fired 100 ms late and delayed 100 ms reaches the host when its step runs, in either order
TEST(OrbitalSimulatedLoopback, RefusesTimingThatUsesUpTheWholeStep) {
  // When: timer lateness and link delay add up to a step interval
  Timing timing;
  timing.max_timer_lateness = milliseconds{100};
  timing.max_link_delay = milliseconds{100};
  const bool keeps = keepsTimingContract(makeWholeGame(1), timing);

  // Then: the run does not keep the contract
  EXPECT_FALSE(keeps);
}

TEST(OrbitalSimulatedLoopback, RefusesTapBeforeStartCanReachThePhones) {
  // When: a tap comes no later than the start can arrive
  Timing timing;
  timing.max_link_delay = milliseconds{50};
  const bool keeps = keepsTimingContract(Inputs{ROUND, 1, {{PLAYER_A, Point{3, 3}, milliseconds{50}}}}, timing);

  // Then: the run does not keep the contract
  EXPECT_FALSE(keeps);
}

class OrbitalSimulatedLoopbackRefusedTiming : public ::testing::TestWithParam<Timing> {};

/// @brief A step loop a whole step late skips a checkpoint, an overridden delay escapes the drawn bounds, and a step
///        loop reading a clock ahead is a faulty integration
TEST_P(OrbitalSimulatedLoopbackRefusedTiming, RefusesTiming) {
  // When: the timing is checked against the contract
  const bool keeps = keepsTimingContract(makeWholeGame(1), GetParam());

  // Then: the run does not keep the contract
  EXPECT_FALSE(keeps);
}

INSTANTIATE_TEST_SUITE_P(Timings,
                         OrbitalSimulatedLoopbackRefusedTiming,
                         ::testing::Values(makeStepLoopLateByAStep(), makeOverriddenLinkDelay(), makeStepClockAhead()),
                         refusedTimingName);

/// @section playOverSimulatedLoopback

/// @brief Same seeds, same run: a failing seed replays exactly
TEST(OrbitalSimulatedLoopback, ReplaysRunOfSameSeeds) {
  // Given: a run of a whole game with jitter
  const Observations first = playOverSimulatedLoopback(makeWholeGame(5), makeJitter(5));

  // When: the same inputs run again with the same timing
  const Observations second = playOverSimulatedLoopback(makeWholeGame(5), makeJitter(5));

  // Then: the timeline and the link log are the same
  EXPECT_EQ(describeTimeline(second), describeTimeline(first));
  EXPECT_EQ(second.link_log, first.link_log);
}

/// @subsection transport guarantee

/// @brief The links deliver each fact once and in order however the delays fall; a delay beyond the contract only
///        makes the facts late
TEST(OrbitalSimulatedLoopback, DeliversEachPhonesFactsOnceInOrderUnderAnyDelay) {
  // When: a whole game runs with delays of up to two seconds
  Timing timing;
  timing.variation_seed = 11;
  timing.max_link_delay = milliseconds{2000};
  const Observations realization = playOverSimulatedLoopback(makeWholeGame(11), timing);

  // Then: per player, the host received exactly the device's facts, in the device's order
  for (const PlayerId& player : {PlayerId{PLAYER_A}, PlayerId{PLAYER_B}}) {
    std::vector<OrderSubmitted> submitted;
    for (const SubmissionReceipt& receipt : realization.host.submission_receipts) {
      if (receipt.submitted.player == player) {
        submitted.push_back(receipt.submitted);
      }
    }
    std::vector<OrderTransmitted> transmitted;
    for (const TransmissionReceipt& receipt : realization.host.receipts) {
      if (receipt.transmitted.player == player) {
        transmitted.push_back(receipt.transmitted);
      }
    }
    EXPECT_EQ(submitted, realization.devices.at(player).submitted) << player;
    EXPECT_EQ(transmitted, realization.devices.at(player).transmitted) << player;
  }
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

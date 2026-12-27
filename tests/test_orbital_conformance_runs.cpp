// Tests for the conformance runs of the loopback realization over its platform simulation and the comparison with the
// Domain Application: the same inputs run under varied timing, within the timing contract and outside it.

#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/transmission_schedule_policy.hpp"
#include "orbital_conformance/comparison.hpp"
#include "orbital_loopback/conformance_runs.hpp"
#include "platform/orbital/link_delivery_guarantee.hpp"

namespace snake {
namespace orbital {
namespace loopback {

using namespace conformance;
using conformance::describe;  // Otherwise hidden by the describe below
using placements::Record;
using placements::SubmissionReceipt;
using placements::TransmissionReceipt;
using std::chrono::milliseconds;
namespace link_delivery_guarantee = platform::link_delivery_guarantee;
namespace placement_link = placements::placement_link;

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

// A's order 1 completes in step 25, its successor 2 hands over, and so does 3
Inputs makeHandoverChain(unsigned random_seed) {
  return Inputs{ROUND,
                random_seed,
                {
                    {PLAYER_A, Point{3, 11}, atStep(1)},
                    {PLAYER_A, Point{24, 11}, atStep(23)},
                    {PLAYER_A, Point{14, 11}, atStep(45)},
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
  timing.link_delay_fn = [](const placement_link::LinkMessage&) -> std::optional<milliseconds> { return std::nullopt; };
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

// Timing that varies by one of its parts only, each drawn or decided in the order of the events
Timing makeLateTimers() {
  Timing timing;
  timing.max_timer_lateness = milliseconds{2};
  return timing;
}

Timing makeLateStepLoop() {
  Timing timing;
  timing.max_step_lateness = milliseconds{2};
  return timing;
}

Timing makeRangeOfLinkDelays() {
  Timing timing;
  timing.max_link_delay = milliseconds{3};
  return timing;
}

Timing makeLinkDelayHook() {
  Timing timing;
  timing.link_delay_fn = [](const placement_link::LinkMessage&) -> std::optional<milliseconds> { return std::nullopt; };
  return timing;
}

// The name of a varying timing, in the order the every-order refusal test lists them
std::string varyingTimingName(const ::testing::TestParamInfo<Timing>& info) {
  const std::vector<std::string> names{"LateTimers", "LateStepLoop", "RangeOfLinkDelays", "LinkDelayHook"};
  return names.at(info.index);
}

bool startsWith(const std::string& text, const std::string& prefix) { return text.rfind(prefix, 0) == 0; }

std::size_t countStartingWith(const std::vector<std::string>& lines, const std::string& prefix) {
  return static_cast<std::size_t>(std::count_if(
      lines.begin(), lines.end(), [&prefix](const std::string& line) { return startsWith(line, prefix); }));
}

std::string joinedLines(const std::vector<std::string>& lines) {
  std::string text;
  for (const std::string& line : lines) {
    text += line + "\n";
  }
  return text;
}

// A link by its ends, for a failure message
std::string describe(const LinkId& link) {
  return link.direction == placement_link::LinkMessage::Direction::TO_HOST ? link.phone + " to host"
                                                                           : "host to " + link.phone;
}

// The submission records the host received from a player's device, in the order it received them
std::vector<OrderSubmitted> submissionRecordsReceivedFrom(const Record& host, const PlayerId& player) {
  std::vector<OrderSubmitted> records;
  for (const SubmissionReceipt& receipt : host.submission_receipts) {
    if (receipt.submitted.player == player) {
      records.push_back(receipt.submitted);
    }
  }
  return records;
}

// The transmission records the host received from a player's device, in the order it received them
std::vector<OrderTransmitted> transmissionRecordsReceivedFrom(const Record& host, const PlayerId& player) {
  std::vector<OrderTransmitted> records;
  for (const TransmissionReceipt& receipt : host.receipts) {
    if (receipt.transmitted.player == player) {
      records.push_back(receipt.transmitted);
    }
  }
  return records;
}

// The first transmission of a player is delayed by the given time, every other message keeps its drawn delay
LinkDelayFn makeFirstTransmissionDelay(const PlayerId& player, milliseconds delay) {
  return [player, delay, delayed = false](
             const placement_link::LinkMessage& message) mutable -> std::optional<milliseconds> {
    if (delayed || message.phone != player || !std::holds_alternative<OrderTransmitted>(message.message)) {
      return std::nullopt;
    }
    delayed = true;
    return delay;
  };
}

// The phones learn of the conclusion the given time late
LinkDelayFn makeConclusionDelay(milliseconds delay) {
  return [delay](const placement_link::LinkMessage& message) -> std::optional<milliseconds> {
    if (std::holds_alternative<round_authority::RoundConcluded>(message.message)) {
      return delay;
    }
    return std::nullopt;
  };
}

// The first checkpoint whose devices' facts were settled and whose views pass the check
template <typename TCheckFn>
StepId firstSettledCheckpointWhere(const Observations& observations, TCheckFn&& check_fn) {
  for (const auto& [step, checkpoint] : observations.shared_screen.checkpoints) {
    if (settled(step, observations) && check_fn(checkpoint.views)) {
      return step;
    }
  }
  return StepId{-1};
}

// The first settled checkpoint at which A has a selection
StepId firstSettledCheckpointWithSelectionOfA(const Observations& observations) {
  return firstSettledCheckpointWhere(
      observations, [](const game_boundary::Views& views) { return views.selections.selections.count(PLAYER_A) != 0; });
}

// The first settled checkpoint at which A has a handover prospect
StepId firstSettledCheckpointWithHandoverProspectOfA(const Observations& observations) {
  return firstSettledCheckpointWhere(
      observations, [](const game_boundary::Views& views) { return views.handover_prospects.count(PLAYER_A) != 0; });
}

// The first view of A's selection that was settled and shows a selection
ShownSelectionView& firstSettledSelectionOfA(Observations& observations) {
  for (ShownSelectionView& shown : observations.devices.at(PLAYER_A).selection_views) {
    if (settled(shown.view.step, observations) && shown.view.selection) {
      return shown;
    }
  }
  throw std::logic_error{"no settled view of A's selection"};
}

// The number by which a view of A's selection is compared: its position among the views A was shown, from 1
std::string numberOfSelectionViewOfA(const Observations& observations, const ShownSelectionView& shown) {
  const std::vector<ShownSelectionView>& views = observations.devices.at(PLAYER_A).selection_views;
  return std::to_string(&shown - views.data() + 1);
}

// The first prospect A was told after the one told with the start that holds at the end of a step whose devices' facts
// were settled at the shared screen's checkpoint: the last one told from that step
game_boundary::HandoverProspectView& firstSettledChangedProspectOfA(Observations& observations) {
  std::vector<game_boundary::HandoverProspectView>& prospects = observations.devices.at(PLAYER_A).prospects;
  for (std::size_t i = 1; i < prospects.size(); ++i) {
    const bool last_of_step = i + 1 == prospects.size() || prospects[i + 1].step != prospects[i].step;
    if (last_of_step && settled(prospects[i].step, observations)) {
      return prospects[i];
    }
  }
  throw std::logic_error{"no settled change of A's prospect"};
}

// Every handover prospect the host tells a phone arrives the given time late, every other message keeps its drawn delay
LinkDelayFn makeProspectDelay(milliseconds delay) {
  return [delay](const placement_link::LinkMessage& message) -> std::optional<milliseconds> {
    if (std::holds_alternative<game_boundary::HandoverProspectView>(message.message)) {
      return delay;
    }
    return std::nullopt;
  };
}

// A handover prospect other than the given one
round_authority::HandoverProspect makeOtherProspect(round_authority::HandoverProspect prospect) {
  return prospect == round_authority::HandoverProspect::NONE ? round_authority::HandoverProspect::CHOOSE_NOW
                                                             : round_authority::HandoverProspect::NONE;
}

}  // namespace

/// @section tapsWithinRun

/// @brief Only the players of the run have a device, in the realization as in the reference, so both runs refuse alike
TEST(OrbitalConformanceRuns, RefusesTapOfPlayerWithoutDevice) {
  // When/Then: the taps of inputs with a tap of a third player are refused
  EXPECT_THROW(tapsWithinRun(Inputs{ROUND, 1, {{"Player C", Point{1, 1}, milliseconds{100}}}}), std::invalid_argument);
}

/// @section keepsTimingContract

TEST(OrbitalConformanceRuns, AdmitsTimingThatDeliversEveryTransmissionBeforeItsStep) {
  // When: lateness and delay stay below a step interval
  const bool keeps = keepsTimingContract(makeWholeGame(1), makeJitter(1));

  // Then: the run keeps the contract
  EXPECT_TRUE(keeps);
}

/// @brief A transmission fired 100 ms late and delayed 100 ms reaches the host when its step runs, in either order
TEST(OrbitalConformanceRuns, RefusesTimingThatUsesUpTheWholeStep) {
  // When: timer lateness and link delay add up to a step interval
  Timing timing;
  timing.max_timer_lateness = milliseconds{100};
  timing.max_link_delay = milliseconds{100};
  const bool keeps = keepsTimingContract(makeWholeGame(1), timing);

  // Then: the run does not keep the contract
  EXPECT_FALSE(keeps);
}

TEST(OrbitalConformanceRuns, RefusesTapBeforeStartCanReachThePhones) {
  // When: a tap comes no later than the start can arrive
  Timing timing;
  timing.max_link_delay = milliseconds{50};
  const bool keeps = keepsTimingContract(Inputs{ROUND, 1, {{PLAYER_A, Point{3, 3}, milliseconds{50}}}}, timing);

  // Then: the run does not keep the contract
  EXPECT_FALSE(keeps);
}

/// @brief A tap after the run ends is not played, so it cannot come before the start reaches the phones
TEST(OrbitalConformanceRuns, IgnoresTapAfterTheRunEnds) {
  // When: a tap no later than the start can arrive falls after the time the run lasts
  Timing timing;
  timing.max_link_delay = milliseconds{50};
  const bool keeps =
      keepsTimingContract(Inputs{ROUND, 1, {{PLAYER_A, Point{3, 3}, milliseconds{50}}}, milliseconds{40}}, timing);

  // Then: the run keeps the contract
  EXPECT_TRUE(keeps);
}

class OrbitalConformanceRunsRefusedTiming : public ::testing::TestWithParam<Timing> {};

/// @brief A step loop a whole step late skips a checkpoint, an overridden delay escapes the drawn bounds, and a step
///        loop reading a clock ahead is a faulty integration
TEST_P(OrbitalConformanceRunsRefusedTiming, RefusesTiming) {
  // When: the timing is checked against the contract
  const bool keeps = keepsTimingContract(makeWholeGame(1), GetParam());

  // Then: the run does not keep the contract
  EXPECT_FALSE(keeps);
}

INSTANTIATE_TEST_SUITE_P(Timings,
                         OrbitalConformanceRunsRefusedTiming,
                         ::testing::Values(makeStepLoopLateByAStep(), makeOverriddenLinkDelay(), makeStepClockAhead()),
                         refusedTimingName);

/// @section playInPlatformApplication
///
/// @subsection within the timing contract

/// @brief Without lateness or delay, the simulation reproduces what the directly wired loopback tests show
TEST(OrbitalConformanceRuns, AgreesWithDomainApplicationOnTime) {
  // When: a whole game runs in the Domain Application and over the loopback without lateness or delay
  const Inputs inputs = makeWholeGame(7);
  const Comparison comparison = compare(playInDomainApplication(inputs), playInPlatformApplication(inputs, {}));

  // Then: the observations agree and nothing is set aside
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
  EXPECT_TRUE(comparison.set_aside.empty()) << joinedLines(comparison.set_aside);
}

class OrbitalConformanceRunsJitter : public ::testing::TestWithParam<unsigned> {};

/// @brief Seeded lateness, delays and shuffled simultaneous events within the contract change no fact
TEST_P(OrbitalConformanceRunsJitter, AgreesWithDomainApplicationOverWholeGame) {
  // When: the game runs in the Domain Application and over the loopback with seeded jitter
  const Inputs inputs = makeWholeGame(GetParam());
  const Timing timing = makeJitter(GetParam());
  const Comparison comparison = compare(playInDomainApplication(inputs), playInPlatformApplication(inputs, timing));

  // Then: the timing is within the contract, and the observations agree
  ASSERT_TRUE(keepsTimingContract(inputs, timing));
  EXPECT_TRUE(comparison.agrees()) << "random seed and variation seed " << GetParam() << "\n"
                                   << joinedLines(comparison.divergences);
}

/// @brief Handovers depend on when selections, transmissions and steps meet on the host
TEST_P(OrbitalConformanceRunsJitter, AgreesWithDomainApplicationOverHandoverChain) {
  // When: the chain runs in the Domain Application and over the loopback with seeded jitter
  const Inputs inputs = makeHandoverChain(GetParam());
  const Timing timing = makeJitter(GetParam());
  const Observations reference = playInDomainApplication(inputs);
  const Comparison comparison = compare(reference, playInPlatformApplication(inputs, timing));

  // Then: the timing is within the contract, the reference counts a chain of two handovers, and the observations
  //       agree
  ASSERT_TRUE(keepsTimingContract(inputs, timing));
  std::size_t handovers = 0;
  for (const game_boundary::StepReport& step : reference.shared_screen.steps) {
    handovers += step.handovers.size();
  }
  EXPECT_EQ(handovers, 2U);
  EXPECT_TRUE(comparison.agrees()) << "random seed and variation seed " << GetParam() << "\n"
                                   << joinedLines(comparison.divergences);
}

/// @brief Any player of the game may start it: B's start reaches the host over B's own link
TEST_P(OrbitalConformanceRunsJitter, AgreesWithDomainApplicationWhenPlayerBStarts) {
  // When: player B starts the game, which runs in the Domain Application and over the loopback with seeded jitter
  Inputs inputs = makeWholeGame(GetParam());
  inputs.starter = PLAYER_B;
  const Timing timing = makeJitter(GetParam());
  const auto [realization, diagnosis] = playInPlatformApplicationWithDiagnosis(inputs, timing);
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the timing is within the contract, B's phone sent the start, and the observations agree
  ASSERT_TRUE(keepsTimingContract(inputs, timing));
  EXPECT_EQ(std::count_if(diagnosis.link_log.begin(),
                          diagnosis.link_log.end(),
                          [](const std::string& line) {
                            return line.find(std::string{PLAYER_B} + " to host: start of " + PLAYER_B) !=
                                   std::string::npos;
                          }),
            1)
      << joinedLines(diagnosis.link_log);
  EXPECT_TRUE(comparison.agrees()) << "random seed and variation seed " << GetParam() << "\n"
                                   << joinedLines(comparison.divergences);
}

INSTANTIATE_TEST_SUITE_P(Seeds, OrbitalConformanceRunsJitter, ::testing::Range(1U, 21U));

/// @brief Same seeds, same run: a failing seed replays exactly
TEST(OrbitalConformanceRuns, ReplaysRunOfSameSeeds) {
  // Given: a run of a whole game with jitter
  const auto [first, first_diagnosis] = playInPlatformApplicationWithDiagnosis(makeWholeGame(5), makeJitter(5));

  // When: the same inputs run again with the same timing
  const auto [second, second_diagnosis] = playInPlatformApplicationWithDiagnosis(makeWholeGame(5), makeJitter(5));

  // Then: the timeline and the link log are the same
  EXPECT_EQ(describeTimeline(second), describeTimeline(first));
  EXPECT_EQ(second_diagnosis.link_log, first_diagnosis.link_log);
}

/// @brief A run lasts as long as its inputs say in both runs, whatever taps come later
TEST(OrbitalConformanceRuns, PlaysNoTapAfterTheRunEnds) {
  // When: a run that lasts ten steps, with a tap at step 30, plays in the Domain Application and over the loopback
  const Inputs inputs{ROUND, 3, {{PLAYER_A, Point{12, 8}, atStep(30)}}, atStep(10)};
  const Observations reference = playInDomainApplication(inputs);
  const Comparison comparison = compare(reference, playInPlatformApplication(inputs, Timing{}));

  // Then: both stop at step 10 and agree
  EXPECT_EQ(reference.shared_screen.steps.back().step, StepId{10});
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
}

/// @brief Inputs list taps in any order; both runs play them in time order
TEST(OrbitalConformanceRuns, PlaysTapsInTimeOrder) {
  // When: A's later tap is listed first, and the inputs play in the Domain Application and over the loopback
  const Inputs inputs{ROUND, 3, {{PLAYER_A, Point{20, 3}, atStep(6)}, {PLAYER_A, Point{12, 8}, atStep(3)}}, atStep(10)};
  const Observations reference = playInDomainApplication(inputs);
  const Observations realization = playInPlatformApplication(inputs, Timing{});
  const Comparison comparison = compare(reference, realization);

  // Then: both runs submit the earlier tap first, and the observations agree
  const OrderSubmitted first_in_reference = submissionRecordsOf(reference.devices.at(PLAYER_A).records).front();
  const OrderSubmitted first_in_realization = submissionRecordsOf(realization.devices.at(PLAYER_A).records).front();
  EXPECT_EQ(first_in_reference.target, (Point{12, 8}));
  EXPECT_EQ(first_in_reference.submitted_at, StepId{3});
  EXPECT_EQ(first_in_realization, first_in_reference);
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
}

/// @brief A delay hook that keeps state starts afresh in every run, so one timing gives the same run every time
TEST(OrbitalConformanceRuns, ReplaysRunOfSameTimingWithDelayHook) {
  // Given: a run whose timing delays A's first transmission by a second
  Timing timing;
  timing.link_delay_fn = makeFirstTransmissionDelay(PLAYER_A, milliseconds{1000});
  const PlatformDiagnosis first = playInPlatformApplicationWithDiagnosis(makeHandoverChain(3), timing).second;

  // When: the same inputs run again with the same timing
  const PlatformDiagnosis second = playInPlatformApplicationWithDiagnosis(makeHandoverChain(3), timing).second;

  // Then: the link log is the same
  EXPECT_EQ(second.link_log, first.link_log);
}

/// @brief A submission record has no step to arrive by: one from just before the conclusion may arrive after it, is
///        rejected, and is set aside, as the conclusion clears the selection it would show in both runs
TEST(OrbitalConformanceRuns, SetsAsideSubmissionRecordThatArrivesAfterTheConclusion) {
  // When: the game runs in the Domain Application and over the loopback; A taps 50 ms before the time limit, and
  //       every message takes 110 ms
  const Inputs inputs{ROUND, 7, {{PLAYER_A, Point{12, 8}, pacing_policy::GAME_DURATION - milliseconds{50}}}};
  Timing timing;
  timing.min_link_delay = milliseconds{110};
  timing.max_link_delay = milliseconds{110};
  const Comparison comparison = compare(playInDomainApplication(inputs), playInPlatformApplication(inputs, timing));

  // Then: the timing is within the contract; the observations agree; the record, the last of A's device, was never
  //       shown on the realization's shared screen, so its counterpart on the reference's is set aside
  ASSERT_TRUE(keepsTimingContract(inputs, timing));
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
  EXPECT_EQ(comparison.set_aside,
            (std::vector<std::string>{
                "shared screen, never shown: submitted Player A #1 to (12,8) in step 599 replacing - round 1"}));
}

/// @subsection Link Delivery Guarantee

/// @brief Every link, both ways, keeps the Link Delivery Guarantee however the delays fall; a delay beyond the timing
///        contract only makes the messages late
TEST(OrbitalConformanceRuns, KeepsLinkDeliveryGuaranteeOnEveryLinkUnderAnyDelay) {
  // When: a whole game runs with delays of up to two seconds
  Timing timing;
  timing.variation_seed = 11;
  timing.max_link_delay = milliseconds{2000};
  const auto [realization, diagnosis] = playInPlatformApplicationWithDiagnosis(makeWholeGame(11), timing);

  // Then: each phone's link to the host and the host's link to it carried messages and kept the guarantee
  ASSERT_EQ(diagnosis.links.size(), 4U);
  for (const auto& [link, traffic] : diagnosis.links) {
    EXPECT_TRUE(link_delivery_guarantee::isKept(traffic.sent, traffic.delivered)) << describe(link);
  }
}

/// @brief End to end over the links: the host received exactly the facts each device made, in the device's order
TEST(OrbitalConformanceRuns, DeliversEachPhonesFactsOnceInOrderUnderAnyDelay) {
  // When: a whole game runs with delays of up to two seconds
  Timing timing;
  timing.variation_seed = 11;
  timing.max_link_delay = milliseconds{2000};
  const auto [realization, diagnosis] = playInPlatformApplicationWithDiagnosis(makeWholeGame(11), timing);

  // Then: per player, the host received exactly the device's facts, in the device's order
  for (const PlayerId& player : {PlayerId{PLAYER_A}, PlayerId{PLAYER_B}}) {
    EXPECT_EQ(submissionRecordsReceivedFrom(diagnosis.host, player),
              submissionRecordsOf(realization.devices.at(player).records))
        << player;
    EXPECT_EQ(transmissionRecordsReceivedFrom(diagnosis.host, player),
              transmissionRecordsOf(realization.devices.at(player).records))
        << player;
  }
}

/// @brief The simulated links lose nothing: once the run has played out, every message sent has arrived
TEST(OrbitalConformanceRuns, DeliversEveryLinkMessageByTheEndOfTheRun) {
  // When: a whole game runs with delays of up to two seconds
  Timing timing;
  timing.variation_seed = 11;
  timing.max_link_delay = milliseconds{2000};
  const auto [realization, diagnosis] = playInPlatformApplicationWithDiagnosis(makeWholeGame(11), timing);

  // Then: on every link as many messages arrived as were sent
  ASSERT_EQ(diagnosis.links.size(), 4U);
  for (const auto& [link, traffic] : diagnosis.links) {
    EXPECT_EQ(traffic.delivered.size(), traffic.sent) << describe(link);
  }
}

/// @subsection outside the timing contract

/// @brief A late transmission runs a step late, which the host logs and the comparison reports
TEST(OrbitalConformanceRuns, ReportsLateTransmissionAsDivergence) {
  // When: the game runs in the Domain Application and over the loopback, and A's first transmission takes a second
  //       to reach the host
  const Inputs inputs = makeWholeGame(7);
  Timing timing;
  timing.link_delay_fn = makeFirstTransmissionDelay(PLAYER_A, milliseconds{1000});
  const Comparison comparison = compare(playInDomainApplication(inputs), playInPlatformApplication(inputs, timing));

  // Then: the shared screen showed the transmission only after the step it was scheduled to take part in
  EXPECT_EQ(
      countStartingWith(comparison.divergences, "shared screen, shown after its step 22: transmitted Player A #1"), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief A late order never runs when a newer one of its player is due in the same step
TEST(OrbitalConformanceRuns, ReportsSupersededTransmissionAsDivergence) {
  // When: the inputs run in the Domain Application and over the loopback; A selects before the first opportunity
  //       and again before the second, and the first transmission reaches the host only just after the second
  //       opportunity
  const StepId first = transmission_schedule_policy::FIRST_OPPORTUNITY;
  const StepId second = transmission_schedule_policy::nextOpportunityAfter(first);
  const Inputs inputs{ROUND,
                      7,
                      {
                          {PLAYER_A, Point{12, 8}, milliseconds{100}},
                          {PLAYER_A, Point{20, 3}, atStep(first.value + 4)},
                      },
                      atStep(second.value + 5)};
  Timing timing;
  timing.link_delay_fn =
      makeFirstTransmissionDelay(PLAYER_A, atStep(second.value) - atStep(first.value) + milliseconds{50});
  const Comparison comparison = compare(playInDomainApplication(inputs), playInPlatformApplication(inputs, timing));

  // Then: the shared screen showed the first transmission only after the step it was scheduled to take part in
  EXPECT_EQ(countStartingWith(comparison.divergences, "shared screen, shown after its step 2: transmitted Player A #1"),
            1U)
      << joinedLines(comparison.divergences);
}

/// @brief A transmission scheduled for a step up to the concluding one must take part in it, so the conclusion cannot
///        cut it off
TEST(OrbitalConformanceRuns, ReportsTransmissionNeverShownByItsStepAsDivergence) {
  // When: the game runs in the Domain Application and over the loopback; A selects before the last opportunity, and
  //       its transmission takes until after the game to arrive
  const StepId last = transmission_schedule_policy::opportunitiesOfRound().back();
  const Inputs inputs{ROUND, 7, {{PLAYER_A, Point{12, 8}, atStep(last.value - 1)}}};
  Timing timing;
  timing.link_delay_fn = makeFirstTransmissionDelay(PLAYER_A, pacing_policy::GAME_DURATION);
  const Comparison comparison = compare(playInDomainApplication(inputs), playInPlatformApplication(inputs, timing));

  // Then: the shared screen never showed the transmission by the step it was scheduled to take part in
  EXPECT_EQ(
      countStartingWith(comparison.divergences, "shared screen, never shown by its step 600: transmitted Player A #1"),
      1U)
      << joinedLines(comparison.divergences);
}

/// @brief A transmission from the concluding step on has no step left to take part in, so the conclusion may cut it off
TEST(OrbitalConformanceRuns, SetsAsideTransmissionRecordFromConcludingStepNeverShown) {
  // Given: an agreeing run of the handover chain in which A's device made one more transmission record in the
  //        concluding step, which the shared screen never showed
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  OrderTransmitted cut_off = transmissionRecordsOf(realization.devices.at(PLAYER_A).records).back();
  cut_off.order = OrderNumber{cut_off.order.value + 1};
  cut_off.transmitted_at = realization.shared_screen.steps.back().step;
  realization.devices.at(PLAYER_A).records.emplace_back(cut_off);

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the observations agree, and the record is set aside
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
  EXPECT_EQ(comparison.set_aside, (std::vector<std::string>{"device of Player A: " + describe(cut_off)}));
}

/// @brief The conclusion clears every selection, so the concluding checkpoint shows none, whatever records were cut off
TEST(OrbitalConformanceRuns, ReportsSelectionKeptAtConcludingCheckpointAsDivergence) {
  // Given: the run in which A's last submission record arrives after the conclusion, whose realization still shows
  //        that selection at the concluding checkpoint
  const Inputs inputs{ROUND, 7, {{PLAYER_A, Point{12, 8}, pacing_policy::GAME_DURATION - milliseconds{50}}}};
  Timing timing;
  timing.min_link_delay = milliseconds{110};
  timing.max_link_delay = milliseconds{110};
  Observations realization = playInPlatformApplication(inputs, timing);
  const StepId concluding = realization.shared_screen.steps.back().step;
  const OrderSubmitted kept = submissionRecordsOf(realization.devices.at(PLAYER_A).records).back();
  realization.shared_screen.checkpoints.at(concluding).views.selections.selections[PLAYER_A] =
      order_selection_authority::Selection{
          Order{kept.round, kept.order, kept.player, kept.target}, kept.submitted_at, kept.replaced};

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the selections at the concluding checkpoint diverge
  EXPECT_EQ(countStartingWith(comparison.divergences,
                              "shared screen, checkpoint " + std::to_string(concluding.value) + ", selections"),
            1U)
      << joinedLines(comparison.divergences);
}

/// @brief Under the timing contract a submission record arrives within a step interval, so only one of the step before
///        the concluding one or later may be cut off by the conclusion
TEST(OrbitalConformanceRuns, ReportsSubmissionRecordNeverShownLongBeforeConclusionAsDivergence) {
  // Given: an agreeing run of the handover chain in which A made one more submission record, five steps before the
  //        concluding step, as the last of A's records; the reference showed it, the realization's shared screen never
  const Inputs inputs = makeHandoverChain(3);
  Observations reference = playInDomainApplication(inputs);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  const StepId concluding = realization.shared_screen.steps.back().step;
  const OrderSubmitted last = submissionRecordsOf(realization.devices.at(PLAYER_A).records).back();
  const OrderSubmitted dropped{
      last.round, OrderNumber{last.order.value + 1}, PLAYER_A, last.target, StepId{concluding.value - 5}, std::nullopt};
  reference.devices.at(PLAYER_A).records.emplace_back(dropped);
  reference.shared_screen.records.push_back(ShownRecord{dropped, dropped.submitted_at});
  realization.devices.at(PLAYER_A).records.emplace_back(dropped);

  // When: the runs are compared
  const Comparison comparison = compare(reference, realization);

  // Then: the record is reported as never shown and not cut off, not set aside
  EXPECT_EQ(countStartingWith(comparison.divergences,
                              "shared screen, never shown and not cut off by the conclusion: " + describe(dropped)),
            1U)
      << joinedLines(comparison.divergences);
  EXPECT_EQ(countStartingWith(comparison.set_aside, "shared screen, never shown: " + describe(dropped)), 0U)
      << joinedLines(comparison.set_aside);
}

/// @brief Without a conclusion nothing can cut a record off
TEST(OrbitalConformanceRuns, ReportsSubmissionRecordNeverShownInRunWithoutConclusionAsDivergence) {
  // Given: an agreeing run that ends at step 100, before the game concludes, in which A made one more submission
  //        record in the last step as the last of A's records; the reference showed it, the realization's shared
  //        screen never
  const Inputs inputs{ROUND, 7, {{PLAYER_A, Point{12, 8}, atStep(5)}}, atStep(100)};
  Observations reference = playInDomainApplication(inputs);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  ASSERT_TRUE(realization.shared_screen.conclusions.empty());
  const StepId last_step = realization.shared_screen.steps.back().step;
  const OrderSubmitted dropped{ROUND, OrderNumber{2}, PLAYER_A, Point{20, 3}, last_step, std::nullopt};
  reference.devices.at(PLAYER_A).records.emplace_back(dropped);
  reference.shared_screen.records.push_back(ShownRecord{dropped, last_step});
  realization.devices.at(PLAYER_A).records.emplace_back(dropped);

  // When: the runs are compared
  const Comparison comparison = compare(reference, realization);

  // Then: the record is reported as never shown and not cut off, and nothing is set aside
  EXPECT_EQ(countStartingWith(comparison.divergences,
                              "shared screen, never shown and not cut off by the conclusion: " + describe(dropped)),
            1U)
      << joinedLines(comparison.divergences);
  EXPECT_TRUE(comparison.set_aside.empty()) << joinedLines(comparison.set_aside);
}

/// @brief A phone that learns of the conclusion late still accepts taps; they are set aside, not compared
TEST(OrbitalConformanceRuns, SetsAsideTapsAfterTheConclusion) {
  // When: the game runs in the Domain Application and over the loopback; the phones learn of the conclusion a second
  //       late, and A taps in between
  Inputs inputs = makeWholeGame(7);
  inputs.taps.push_back({PLAYER_A, Point{9, 9}, pacing_policy::GAME_DURATION + milliseconds{100}});
  inputs.until = pacing_policy::GAME_DURATION + milliseconds{500};
  Timing timing;
  timing.link_delay_fn = makeConclusionDelay(milliseconds{1000});
  const Comparison comparison = compare(playInDomainApplication(inputs), playInPlatformApplication(inputs, timing));

  // Then: the observations agree; the accepted tap and its record are set aside
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
  EXPECT_EQ(countStartingWith(comparison.set_aside, "submission outcomes, Player A"), 1U)
      << joinedLines(comparison.set_aside);
  EXPECT_EQ(countStartingWith(comparison.set_aside, "device of Player A: submitted Player A #"), 1U)
      << joinedLines(comparison.set_aside);
}

/// @subsection faulty integration

/// @brief A host whose step loop runs a step ahead of the phones diverges in its steps, not only in what it logs
TEST(OrbitalConformanceRuns, ReportsHostSteppingAheadOfPhonesAsDivergence) {
  // When: the game runs in the Domain Application and over the loopback, and the host's step loop reads a clock one
  //       step ahead of the one it gave the phones
  const Inputs inputs = makeWholeGame(7);
  Timing timing;
  timing.step_clock_ahead = pacing_policy::STEP_INTERVAL;
  const Comparison comparison = compare(playInDomainApplication(inputs), playInPlatformApplication(inputs, timing));

  // Then: steps or checkpoints differ beside the host's own deviations
  EXPECT_GT(countStartingWith(comparison.divergences, "shared screen, step "), 0U)
      << joinedLines(comparison.divergences);
  EXPECT_GT(countStartingWith(comparison.divergences, "shared screen, checkpoint "), 0U)
      << joinedLines(comparison.divergences);
}

/// @section playInPlatformApplicationInEveryOrder

/// @brief Taps at the times of opportunities and steps race the host's step and the phones' timers
TEST(OrbitalConformanceRuns, AgreesWithDomainApplicationInEveryOrderOfSimultaneousEvents) {
  // Given: A selects before the first opportunity and transmits there, as the host steps; at the second opportunity
  //        B taps, as A's and B's timers fire and the host steps
  const StepId first = transmission_schedule_policy::FIRST_OPPORTUNITY;
  const StepId second = transmission_schedule_policy::nextOpportunityAfter(first);
  const Inputs inputs{ROUND,
                      3,
                      {
                          {PLAYER_A, Point{12, 8}, milliseconds{100}},
                          {PLAYER_A, Point{20, 3}, atStep(first.value + 3)},
                          {PLAYER_B, Point{2, 2}, atStep(second.value)},
                      },
                      atStep(second.value + 2)};
  const Observations reference = playInDomainApplication(inputs);

  // When: the inputs run over the loopback once for every order of simultaneous events
  std::size_t runs = 0;
  std::vector<std::string> divergences;
  const bool complete = playInPlatformApplicationInEveryOrder(inputs, {}, 20000, [&](const Observations& realization) {
    ++runs;
    const Comparison comparison = compare(reference, realization);
    divergences.insert(divergences.end(), comparison.divergences.begin(), comparison.divergences.end());
  });

  // Then: every order was played, there were several, and none diverged
  EXPECT_TRUE(complete);
  EXPECT_GT(runs, 1U);
  // The number of orders tried, in the XML report: --gtest_output=xml:<file>, property "runs"
  ::testing::Test::RecordProperty("runs", static_cast<int>(runs));
  EXPECT_TRUE(divergences.empty()) << joinedLines(divergences);
}

class OrbitalConformanceRunsVaryingTiming : public ::testing::TestWithParam<Timing> {};

/// @brief Under another order of ties, timing that varies would give later events other timing, so the next run would
///        meet other ties than its picks were made for, and "every order" would not hold
TEST_P(OrbitalConformanceRunsVaryingTiming, RefusesToPlayEveryOrder) {
  // When/Then: playing every order under the timing is refused
  EXPECT_THROW(playInPlatformApplicationInEveryOrder(makeWholeGame(1), GetParam(), 1, [](const Observations&) {}),
               std::invalid_argument);
}

INSTANTIATE_TEST_SUITE_P(
    Timings,
    OrbitalConformanceRunsVaryingTiming,
    ::testing::Values(makeLateTimers(), makeLateStepLoop(), makeRangeOfLinkDelays(), makeLinkDelayHook()),
    varyingTimingName);

/// @section compare
///
/// @subsection faulty reports

/// @brief A step is reported once and in order; the realization's index by step would hide a repeated report
TEST(OrbitalConformanceRuns, ReportsStepReportedTwiceAsDivergence) {
  // Given: an agreeing run of the handover chain whose host then reports its first step again
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  realization.shared_screen.steps.push_back(realization.shared_screen.steps.front());

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the order of the steps diverges
  EXPECT_EQ(countStartingWith(comparison.divergences, "shared screen, step order: only the realization has `1`"), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief The concluding step is the highest reported one, so a step reported again sets no device's fact aside
TEST(OrbitalConformanceRuns, KeepsConcludingStepWhenEarlierStepIsReportedAgain) {
  // Given: an agreeing run of the handover chain whose host then reports its first step again
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  realization.shared_screen.steps.push_back(realization.shared_screen.steps.front());

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: only the order of the steps diverges, and nothing is set aside
  EXPECT_EQ(comparison.divergences,
            (std::vector<std::string>{"shared screen, step order: only the realization has `1`"}));
  EXPECT_TRUE(comparison.set_aside.empty()) << joinedLines(comparison.set_aside);
}

/// @brief Each player learns the conclusion on their own device; one device reporting it does not stand for the other
TEST(OrbitalSimulatedLoopback, ReportsConclusionMissingOnDeviceAsDivergence) {
  // Given: an agreeing run of the handover chain whose device of B never reported the conclusion
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  realization.devices.at(PLAYER_B).conclusions.clear();

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: only B's conclusion diverges
  EXPECT_EQ(comparison.divergences.size(), 1U) << joinedLines(comparison.divergences);
  EXPECT_EQ(countStartingWith(comparison.divergences, std::string{"conclusion, "} + PLAYER_B), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief The food views name no step, so each one a device was shown counts, in order
TEST(OrbitalSimulatedLoopback, ReportsFoodViewMissingOnDeviceAsDivergence) {
  // Given: an agreeing run of the handover chain whose device of B never reported its last food view
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  realization.devices.at(PLAYER_B).food_views.pop_back();

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: only the count of B's food views diverges
  EXPECT_EQ(comparison.divergences.size(), 1U) << joinedLines(comparison.divergences);
  EXPECT_EQ(countStartingWith(comparison.divergences, std::string{"food views of "} + PLAYER_B + ", count"), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief A food view depends on no selection, so it is compared whenever the device was shown it
TEST(OrbitalSimulatedLoopback, ReportsOtherFoodInFoodViewAsDivergence) {
  // Given: an agreeing run of the handover chain whose device of A showed its first food view with food at (0,0)
  //        holding 9 added
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  realization.devices.at(PLAYER_A).food_views.front().food[FoodId{9}] = Point{0, 0};

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: only A's first food view diverges
  EXPECT_EQ(comparison.divergences.size(), 1U) << joinedLines(comparison.divergences);
  EXPECT_EQ(countStartingWith(comparison.divergences, std::string{"food view of "} + PLAYER_A + ", number 1"), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief A rejected start is the starting player's outcome; reported to another player's side, it diverges for both
TEST(OrbitalSimulatedLoopback, ReportsStartRejectionOnWrongDeviceAsDivergence) {
  // Given: an agreeing run of the handover chain, in which the reference rejected a start of A and the realization
  //        reported that rejection on B's device
  const Inputs inputs = makeHandoverChain(3);
  Observations reference = playInDomainApplication(inputs);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  const game_boundary::StartRejected rejected{PLAYER_A, game_boundary::StartRejectionReason::ALREADY_STARTED};
  reference.devices.at(PLAYER_A).start_rejections.push_back(rejected);
  realization.devices.at(PLAYER_B).start_rejections.push_back(rejected);

  // When: they are compared
  const Comparison comparison = compare(reference, realization);

  // Then: the start rejections of A and of B diverge, and nothing else
  EXPECT_EQ(comparison.divergences.size(), 2U) << joinedLines(comparison.divergences);
  EXPECT_EQ(countStartingWith(comparison.divergences, std::string{"start rejections, "} + PLAYER_A), 1U)
      << joinedLines(comparison.divergences);
  EXPECT_EQ(countStartingWith(comparison.divergences, std::string{"start rejections, "} + PLAYER_B), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief Within one end the order counts across both kinds of record, as the end was shown them
TEST(OrbitalSimulatedLoopback, ReportsRecordsShownInOtherOrderAsDivergence) {
  // Given: an agreeing run of the handover chain whose shared screen showed A's first transmission record after A's
  //        next record, a submission record, so each kind alone keeps its order
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  std::vector<ShownRecord>& shown = realization.shared_screen.records;
  auto of_a_fn = [](const ShownRecord& record) { return playerOf(record.record) == PLAYER_A; };
  auto transmission = std::find_if(shown.begin(), shown.end(), [&of_a_fn](const ShownRecord& record) {
    return of_a_fn(record) && std::holds_alternative<OrderTransmitted>(record.record);
  });
  auto next = std::find_if(std::next(transmission), shown.end(), of_a_fn);
  ASSERT_TRUE(std::holds_alternative<OrderSubmitted>(next->record));
  std::iter_swap(transmission, next);

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the shared screen's records of A diverge
  EXPECT_EQ(countStartingWith(comparison.divergences, std::string{"shared screen, records, "} + PLAYER_A), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief Within one end the order counts across both kinds of record, as the side was told them
TEST(OrbitalSimulatedLoopback, ReportsRecordsToldInOtherOrderAsDivergence) {
  // Given: an agreeing run of the handover chain whose device of A reported its first transmission record after its
  //        next record, a submission record, so each kind alone keeps its order
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  std::vector<OrderRecord>& told = realization.devices.at(PLAYER_A).records;
  auto transmission = std::find_if(told.begin(), told.end(), [](const OrderRecord& record) {
    return std::holds_alternative<OrderTransmitted>(record);
  });
  ASSERT_TRUE(std::holds_alternative<OrderSubmitted>(*std::next(transmission)));
  std::iter_swap(transmission, std::next(transmission));

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: A's records diverge
  EXPECT_EQ(countStartingWith(comparison.divergences, std::string{"records, "} + PLAYER_A), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief The shared screen is a counterpart of its own: what it shows is compared, not only what the players learn
TEST(OrbitalSimulatedLoopback, ReportsTransmissionRecordMissingOnSharedScreenAsDivergence) {
  // Given: an agreeing run of the handover chain whose host never showed A's first transmission record
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  std::vector<ShownRecord>& shown = realization.shared_screen.records;
  shown.erase(std::find_if(shown.begin(), shown.end(), [](const ShownRecord& record) {
    return std::holds_alternative<OrderTransmitted>(record.record) && playerOf(record.record) == PLAYER_A;
  }));

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: only the shared screen's records of A diverge, and the record is reported as skipped before A's later ones
  EXPECT_EQ(countStartingWith(comparison.divergences, std::string{"shared screen, records, "} + PLAYER_A), 1U)
      << joinedLines(comparison.divergences);
  EXPECT_EQ(countStartingWith(comparison.divergences,
                              std::string{"shared screen, never shown before a later record of "} + PLAYER_A +
                                  ": transmitted Player A #1"),
            1U)
      << joinedLines(comparison.divergences);
  EXPECT_EQ(comparison.divergences.size(), 2U) << joinedLines(comparison.divergences);
}

TEST(OrbitalSimulatedLoopback, ReportsStepMissingOnSharedScreenAsDivergence) {
  // Given: an agreeing run of the handover chain whose host never showed its first step
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  realization.shared_screen.steps.erase(realization.shared_screen.steps.begin());

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the shared screen's step 1 diverges
  EXPECT_EQ(countStartingWith(comparison.divergences, "shared screen, step 1: ran only in the reference"), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief Within a player the order of waiting transmissions counts, across players it does not
TEST(OrbitalConformanceRuns, ReportsWaitingTransmissionsOfPlayerInOtherOrderAsDivergence) {
  // Given: an agreeing run of the handover chain whose checkpoint at A's first transmission shows A's transmission and
  //        a later one waiting, in the reference in that order and in the realization the other way round
  const Inputs inputs = makeHandoverChain(3);
  Observations reference = playInDomainApplication(inputs);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  const OrderTransmitted earlier = transmissionRecordsOf(reference.devices.at(PLAYER_A).records).front();
  OrderTransmitted later = earlier;
  later.order = OrderNumber{earlier.order.value + 1};
  reference.shared_screen.checkpoints.at(earlier.transmitted_at).views.transmitted = {earlier, later};
  realization.shared_screen.checkpoints.at(earlier.transmitted_at).views.transmitted = {later, earlier};

  // When: the runs are compared
  const Comparison comparison = compare(reference, realization);

  // Then: the waiting transmissions at that checkpoint diverge
  EXPECT_EQ(
      countStartingWith(comparison.divergences,
                        "shared screen, checkpoint " + std::to_string(earlier.transmitted_at.value) + ", waiting"),
      1U)
      << joinedLines(comparison.divergences);
}

/// @brief A selection is identified by its round, player and number, not only by the player it is filed under
TEST(OrbitalConformanceRuns, ReportsSelectionOfAnotherRoundAsDivergence) {
  // Given: an agreeing run of the handover chain whose settled checkpoint shows A's selection in another round
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  const StepId step = firstSettledCheckpointWithSelectionOfA(realization);
  realization.shared_screen.checkpoints.at(step).views.selections.selections.at(PLAYER_A).order.round =
      RoundId{ROUND.value + 1};

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the selections at that checkpoint diverge
  EXPECT_EQ(countStartingWith(comparison.divergences,
                              "shared screen, checkpoint " + std::to_string(step.value) + ", selections"),
            1U)
      << joinedLines(comparison.divergences);
}

/// @brief A selection is identified by its round, player and number, not only by the player it is filed under
TEST(OrbitalConformanceRuns, ReportsSelectionOfAnotherPlayerAsDivergence) {
  // Given: an agreeing run of the handover chain whose settled checkpoint files a selection of B under A
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  const StepId step = firstSettledCheckpointWithSelectionOfA(realization);
  realization.shared_screen.checkpoints.at(step).views.selections.selections.at(PLAYER_A).order.player = PLAYER_B;

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the selections at that checkpoint diverge
  EXPECT_EQ(countStartingWith(comparison.divergences,
                              "shared screen, checkpoint " + std::to_string(step.value) + ", selections"),
            1U)
      << joinedLines(comparison.divergences);
}

/// @brief Views that depend on selections are compared once the devices' facts are settled
TEST(OrbitalConformanceRuns, ReportsOtherHandoverProspectAtSettledCheckpointAsDivergence) {
  // Given: an agreeing run of the handover chain whose settled checkpoint shows another handover prospect for A
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  const StepId step = firstSettledCheckpointWithHandoverProspectOfA(realization);
  round_authority::HandoverProspect& prospect =
      realization.shared_screen.checkpoints.at(step).views.handover_prospects.at(PLAYER_A);
  prospect = makeOtherProspect(prospect);

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the selections at that checkpoint diverge
  EXPECT_EQ(countStartingWith(comparison.divergences,
                              "shared screen, checkpoint " + std::to_string(step.value) + ", selections"),
            1U)
      << joinedLines(comparison.divergences);
}

/// @brief Until a step is settled on the shared screen, views that depend on selections may differ and are not
///        compared
TEST(OrbitalConformanceRuns, IgnoresOtherHandoverProspectAtUnsettledCheckpoint) {
  // Given: an agreeing run of the handover chain whose checkpoint shows another handover prospect for A and is left
  //        unsettled: the shared screen showed later steps' records before its views
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  const StepId step = firstSettledCheckpointWithHandoverProspectOfA(realization);
  Checkpoint& checkpoint = realization.shared_screen.checkpoints.at(step);
  checkpoint.views.handover_prospects.at(PLAYER_A) =
      makeOtherProspect(checkpoint.views.handover_prospects.at(PLAYER_A));
  checkpoint.records_before = realization.shared_screen.records.size();  // Also later steps' records before the views
  ASSERT_FALSE(settled(step, realization));

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the observations agree
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
}

/// @subsection selection views

/// @brief A phone shows its own selection as the reference's players' end does, once the devices' facts settled
TEST(OrbitalConformanceRuns, ReportsOtherSelectionInSettledSelectionViewAsDivergence) {
  // Given: an agreeing run of the handover chain whose first settled selection of A is missing from A's view
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  ShownSelectionView& shown = firstSettledSelectionOfA(realization);
  shown.view.selection.reset();
  const std::string number = numberOfSelectionViewOfA(realization, shown);

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the selection of that view of A diverges
  EXPECT_EQ(countStartingWith(comparison.divergences, "selection view of Player A, number " + number + ", selection"),
            1U)
      << joinedLines(comparison.divergences);
}

/// @brief Until the view's step is settled on the shared screen, the view's selection may differ
TEST(OrbitalConformanceRuns, IgnoresOtherSelectionInUnsettledSelectionView) {
  // Given: an agreeing run of the handover chain whose view of A misses the selection at a step left unsettled: the
  //        shared screen showed later steps' records before that step's views
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  ShownSelectionView& shown = firstSettledSelectionOfA(realization);
  shown.view.selection.reset();
  realization.shared_screen.checkpoints.at(shown.view.step).records_before =
      realization.shared_screen.records.size();  // Also later steps' records before the views
  ASSERT_FALSE(settled(shown.view.step, realization));

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the observations agree
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
}

/// @brief The opportunity counts on the schedule alone, so it never waits to settle
TEST(OrbitalConformanceRuns, ReportsOtherOpportunityInUnsettledSelectionViewAsDivergence) {
  // Given: an agreeing run of the handover chain whose unsettled view of A shows another opportunity
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  ShownSelectionView& shown = firstSettledSelectionOfA(realization);
  shown.view.opportunity_of_submission = StepId{shown.view.opportunity_of_submission.value + 1};
  realization.shared_screen.checkpoints.at(shown.view.step).records_before =
      realization.shared_screen.records.size();  // Also later steps' records before the views
  ASSERT_FALSE(settled(shown.view.step, realization));
  const std::string number = numberOfSelectionViewOfA(realization, shown);

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: that view of A diverges
  EXPECT_EQ(countStartingWith(comparison.divergences, "selection view of Player A, number " + number), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief A view names the step from which it holds, so a device whose clock is off shows another step
TEST(OrbitalConformanceRuns, ReportsSelectionViewOfOtherStepAsDivergence) {
  // Given: an agreeing run of the handover chain whose first settled view of A with a selection names the next step
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  ShownSelectionView& shown = firstSettledSelectionOfA(realization);
  shown.view.step = StepId{shown.view.step.value + 1};
  const std::string number = numberOfSelectionViewOfA(realization, shown);

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: that view of A diverges
  EXPECT_GT(countStartingWith(comparison.divergences, "selection view of Player A, number " + number), 0U)
      << joinedLines(comparison.divergences);
}

/// @brief Each change is shown, so a view the device never showed diverges
TEST(OrbitalConformanceRuns, ReportsMissingSelectionViewAsDivergence) {
  // Given: an agreeing run of the handover chain whose device of A did not show its first settled view with a selection
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  std::vector<ShownSelectionView>& views = realization.devices.at(PLAYER_A).selection_views;
  views.erase(views.begin() + (&firstSettledSelectionOfA(realization) - views.data()));

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the number of A's views diverges
  EXPECT_EQ(countStartingWith(comparison.divergences, "selection views of Player A, count"), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief Only the players of the reference are shown selection views, so a further recipient diverges
TEST(OrbitalConformanceRuns, ReportsSelectionViewsShownToPlayerWithoutReferenceDeviceAsDivergence) {
  // Given: an agreeing run of the handover chain in which a Player C is also shown A's selection views
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  realization.devices["Player C"].selection_views = realization.devices.at(PLAYER_A).selection_views;

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the number of C's views diverges
  EXPECT_EQ(countStartingWith(comparison.divergences, "selection views of Player C, count"), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief A device learns the conclusion late and labels its view of it with its own clock, so that view is set aside
TEST(OrbitalConformanceRuns, SetsAsideSelectionViewShownAfterDeviceLearnedConclusion) {
  // Given: an agreeing run of the handover chain whose device of A shows a further view after it learned the
  // conclusion, labeled with an early step
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  ShownSelectionView late = realization.devices.at(PLAYER_A).selection_views.front();
  late.after_conclusion = true;
  realization.devices.at(PLAYER_A).selection_views.push_back(late);

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the observations agree
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
}

/// @subsection handover prospects

/// @brief A phone shows its player's prospect from the step the host names, as the reference's players' end does
TEST(OrbitalConformanceRuns, ReportsOtherHandoverProspectAsDivergence) {
  // Given: an agreeing run of the handover chain in which A is told another prospect at its first settled change
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  game_boundary::HandoverProspectView& view = firstSettledChangedProspectOfA(realization);
  view.prospect = makeOtherProspect(view.prospect);
  const StepId step = view.step;

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: A's prospect at that step diverges
  EXPECT_EQ(
      countStartingWith(comparison.divergences, "handover prospect of Player A at step " + std::to_string(step.value)),
      1U)
      << joinedLines(comparison.divergences);
}

/// @brief A player's side shows its own player's prospect, as at the reference's players' end
TEST(OrbitalConformanceRuns, ReportsProspectOfOtherPlayerAsDivergence) {
  // Given: an agreeing run of the handover chain in which A's side is told B's view at A's first settled change
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  game_boundary::HandoverProspectView& view = firstSettledChangedProspectOfA(realization);
  view.player = PLAYER_B;
  const StepId step = view.step;

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: A's prospect at that step diverges
  EXPECT_EQ(
      countStartingWith(comparison.divergences, "handover prospect of Player A at step " + std::to_string(step.value)),
      1U)
      << joinedLines(comparison.divergences);
}

/// @brief Only the players of the reference are shown prospects, so a further recipient diverges
TEST(OrbitalConformanceRuns, ReportsProspectsShownToPlayerWithoutReferenceDeviceAsDivergence) {
  // Given: an agreeing run of the handover chain in which a Player C is also shown A's prospects
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  realization.devices["Player C"].prospects = realization.devices.at(PLAYER_A).prospects;

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: C's prospects diverge
  EXPECT_GT(countStartingWith(comparison.divergences, "handover prospect of Player C"), 0U)
      << joinedLines(comparison.divergences);
}

/// @brief Until a step is settled on the shared screen, the host's prospect may differ
TEST(OrbitalConformanceRuns, IgnoresOtherHandoverProspectAtUnsettledStep) {
  // Given: an agreeing run of the handover chain in which A is told another prospect at its first settled change,
  //        whose step is left unsettled: the shared screen showed later steps' records before its views
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  game_boundary::HandoverProspectView& view = firstSettledChangedProspectOfA(realization);
  view.prospect = makeOtherProspect(view.prospect);
  realization.shared_screen.checkpoints.at(view.step).records_before =
      realization.shared_screen.records.size();  // Also later steps' records before the views
  ASSERT_FALSE(settled(view.step, realization));

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: no prospect of A diverges
  EXPECT_EQ(countStartingWith(comparison.divergences, "handover prospect of Player A"), 0U)
      << joinedLines(comparison.divergences);
}

/// @brief A prospect names the step from which it holds, so its arrival in a later step is no divergence
TEST(OrbitalConformanceRuns, AgreesWithDomainApplicationWhenProspectsArriveLate) {
  // Given: the handover chain, with every prospect reaching its phone a step and a half late
  const Inputs inputs = makeHandoverChain(3);
  Timing timing;
  timing.link_delay_fn = makeProspectDelay(milliseconds{300});

  // When: it runs over the loopback and is compared with the Domain Application's run
  const Observations realization = playInPlatformApplication(inputs, timing);
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the observations agree, and A was told prospects after the start
  EXPECT_TRUE(comparison.agrees()) << joinedLines(comparison.divergences);
  EXPECT_GT(realization.devices.at(PLAYER_A).prospects.size(), 1U);
}

/// @brief Only the devices make records, so the shared screen shows none of a player without one
TEST(OrbitalConformanceRuns, ReportsRecordShownOfPlayerWithoutDeviceAsDivergence) {
  // Given: an agreeing run of the handover chain whose shared screen also showed A's first transmission record as if
  //        of a third player without a device
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  OrderTransmitted record = transmissionRecordsOf(realization.devices.at(PLAYER_A).records).front();
  record.player = "Player C";
  realization.shared_screen.records.push_back(ShownRecord{record, realization.shared_screen.steps.back().step});

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the shared screen's records of that player diverge
  EXPECT_EQ(countStartingWith(comparison.divergences, "shared screen, records, Player C"), 1U)
      << joinedLines(comparison.divergences);
}

/// @brief A record from the concluding step on is set aside only as a device's own, so one of a player without a device
///        still diverges
TEST(OrbitalConformanceRuns, ReportsRecordFromConcludingStepShownOfPlayerWithoutDeviceAsDivergence) {
  // Given: an agreeing run of the handover chain whose shared screen also showed A's first transmission record as if
  //        of a third player without a device, made in the concluding step
  const Inputs inputs = makeHandoverChain(3);
  Observations realization = playInPlatformApplication(inputs, Timing{});
  const StepId concluding = realization.shared_screen.steps.back().step;
  OrderTransmitted record = transmissionRecordsOf(realization.devices.at(PLAYER_A).records).front();
  record.player = "Player C";
  record.transmitted_at = concluding;
  realization.shared_screen.records.push_back(ShownRecord{record, concluding});

  // When: it is compared with the Domain Application's run
  const Comparison comparison = compare(playInDomainApplication(inputs), realization);

  // Then: the shared screen's records of that player diverge
  EXPECT_EQ(countStartingWith(comparison.divergences, "shared screen, records, Player C"), 1U)
      << joinedLines(comparison.divergences);
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

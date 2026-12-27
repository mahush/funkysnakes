// Tests for the Orbital Round Authority: scoring of steps, conclusion and result.

#include <gtest/gtest.h>

#include <set>
#include <tuple>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "domain/orbital/round_authority.hpp"

namespace snake {
namespace orbital {

namespace {

using round_authority::Result;
using round_authority::State;

constexpr RoundId ROUND{1};
const std::set<PlayerId> BOTH_ALIVE{PLAYER_A, PLAYER_B};

State runningRound() { return round_authority::startRound(ROUND, {PLAYER_A, PLAYER_B}); }

// Transmission of an order of player A that replaced no earlier selection
OrderTransmitted makeOrderTransmittedByA(int order, int submitted_in, int transmitted_in) {
  return OrderTransmitted{
      ROUND, OrderNumber{order}, PLAYER_A, Point{0, 0}, StepId{submitted_in}, StepId{transmitted_in}, std::nullopt};
}

// Completion of an order of player A
OrderEnded makeCompletedOrderEnded(int order) {
  return OrderEnded{OrderNumber{order}, PLAYER_A, EndReason::COMPLETED, std::nullopt};
}

// Activation of an order of player A that interrupted nothing
OrderActivated makeOrderActivated(int order) { return OrderActivated{OrderNumber{order}, PLAYER_A, std::nullopt, {}}; }

// A step of a running round that concludes nothing
State step(State state, int at, const std::vector<ActivationOutcome>& activations, const ArenaEvents& events) {
  return std::get<0>(round_authority::observeStep(std::move(state), StepId{at}, activations, events, BOTH_ALIVE));
}

// Round in which A's order 1 executed from step 2 and completed in step 15, and successor 2, submitted in step 10
// while 1 executed and transmitted at the first opportunity after, step 21, activated in step 22
State withSuccessorExecuting() {
  State state = std::get<0>(round_authority::observeTransmission(runningRound(), makeOrderTransmittedByA(1, 0, 1)));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = std::get<0>(round_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21)));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  return step(std::move(state), 22, {makeOrderActivated(2)}, {});
}

// Round in which 1 handed over to 2, which completed in step 25: the chain has one handover
State withOneHandover() { return step(withSuccessorExecuting(), 25, {}, {makeCompletedOrderEnded(2)}); }

}  // namespace

/// @section round_authority::startRound

TEST(OrbitalRoundAuthority, StartsRunningWithZeroPointsAndFullDuration) {
  // When: a round starts
  round_authority::View view = round_authority::view(runningRound());

  // Then: both players have no points and all 600 steps remain
  EXPECT_EQ(view.players.at(PLAYER_A).banked, 0);
  EXPECT_EQ(view.players.at(PLAYER_B).banked, 0);
  EXPECT_EQ(view.steps_to_time_limit, 600);
  EXPECT_TRUE(round_authority::isRunning(runningRound()));
}

/// @section round_authority::observeStep

/// @subsection scoring

TEST(OrbitalRoundAuthority, ShowsBankedAndHeldPointsSeparately) {
  // When: a step with food during an order and food without an order is observed
  auto [state, state_handovers, concluded] = round_authority::observeStep(
      runningRound(),
      StepId{1},
      {},
      {FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{1}}, FoodCollected{PLAYER_B, Point{2, 2}, std::nullopt}},
      BOTH_ALIVE);

  // Then: A has 10 held points, B 5 banked points, and the round goes on
  round_authority::View view = round_authority::view(state);
  EXPECT_EQ(view.players.at(PLAYER_A).banked, 0);
  EXPECT_EQ(view.players.at(PLAYER_A).held, 10);
  EXPECT_EQ(view.players.at(PLAYER_B).banked, 5);
  EXPECT_FALSE(concluded.has_value());
}

/// @brief F's +20 count once F actually completes
TEST(OrbitalRoundAuthority, BanksHeldPointsOnCompletion) {
  // Given: order F of A holds 20 points
  State state = step(
      runningRound(),
      1,
      {},
      {FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{1}}, FoodCollected{PLAYER_A, Point{2, 1}, OrderNumber{1}}});

  // When: F completes
  State banked = step(state, 2, {}, {makeCompletedOrderEnded(1)});

  // Then: the 20 points are banked and nothing is held any more
  round_authority::View view = round_authority::view(banked);
  EXPECT_EQ(view.players.at(PLAYER_A).banked, 20);
  EXPECT_EQ(view.players.at(PLAYER_A).held, 0);
}

TEST(OrbitalRoundAuthority, DropsHeldPointsOfInterruptedOrder) {
  // Given: order F of A holds 10 points
  State state = step(runningRound(), 1, {}, {FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{1}}});

  // When: F is interrupted
  State interrupted =
      step(state, 2, {}, {OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::INTERRUPTED, OrderNumber{2}}});

  // Then: the points are gone and the banked score is unchanged
  round_authority::View view = round_authority::view(interrupted);
  EXPECT_EQ(view.players.at(PLAYER_A).banked, 0);
  EXPECT_EQ(view.players.at(PLAYER_A).held, 0);
}

/// @brief Food collected during an order and its completion in the same step count in order
TEST(OrbitalRoundAuthority, BanksFoodCollectedOnArrivalStep) {
  // When: a step with collection during order 1 followed by its completion is observed
  State state =
      step(runningRound(), 1, {}, {FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{1}}, makeCompletedOrderEnded(1)});

  // Then: the points are banked
  EXPECT_EQ(round_authority::view(state).players.at(PLAYER_A).banked, 10);
}

TEST(OrbitalRoundAuthority, AwardsNoPointsForCompletionAlone) {
  // When: the completion of an order without held points is observed
  State state = step(runningRound(), 1, {}, {makeCompletedOrderEnded(1)});

  // Then: A has no points
  EXPECT_EQ(round_authority::view(state).players.at(PLAYER_A).banked, 0);
}

/// @brief A newer order's own points start fresh; the interrupted order's points do not move over
TEST(OrbitalRoundAuthority, KeepsHeldPointsPerOrder) {
  // Given: order F of A holds 10 points
  State state = step(runningRound(), 1, {}, {FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{1}}});

  // When: G interrupts F and collects food
  State next = step(state,
                    2,
                    {},
                    {OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::INTERRUPTED, OrderNumber{2}},
                     FoodCollected{PLAYER_A, Point{2, 1}, OrderNumber{2}}});

  // Then: only G's 10 points are held
  round_authority::View view = round_authority::view(next);
  EXPECT_EQ(view.players.at(PLAYER_A).held, 10);
  EXPECT_EQ(view.players.at(PLAYER_A).banked, 0);
}

/// @brief A penalty counts at once and does not touch an executing order's held points
TEST(OrbitalRoundAuthority, KeepsHeldPointsOnCollisionPenalty) {
  // Given: order F of B holds 10 points
  State state = step(runningRound(), 1, {}, {FoodCollected{PLAYER_B, Point{1, 1}, OrderNumber{1}}});

  // When: B is bitten
  State bitten = step(state, 2, {}, {Bitten{PLAYER_B, PLAYER_A}});

  // Then: B lost ten banked points and F still holds its 10 points
  round_authority::View view = round_authority::view(bitten);
  EXPECT_EQ(view.players.at(PLAYER_B).banked, -10);
  EXPECT_EQ(view.players.at(PLAYER_B).held, 10);
}

/// @brief Players number their orders independently, so equal numbers of two players hold their points apart
TEST(OrbitalRoundAuthority, SettlesHeldPointsOfEachPlayersOrderApart) {
  // Given: A's order 1 and B's order 1 each hold 10 points
  State state = step(
      runningRound(),
      1,
      {},
      {FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{1}}, FoodCollected{PLAYER_B, Point{2, 2}, OrderNumber{1}}});

  // When: A's order 1 completes
  State banked = step(state, 2, {}, {makeCompletedOrderEnded(1)});

  // Then: A banked its 10 points and B's order 1 still holds its own
  round_authority::View view = round_authority::view(banked);
  EXPECT_EQ(view.players.at(PLAYER_A).banked, 10);
  EXPECT_EQ(view.players.at(PLAYER_A).held, 0);
  EXPECT_EQ(view.players.at(PLAYER_B).banked, 0);
  EXPECT_EQ(view.players.at(PLAYER_B).held, 10);
}

/// @brief Points of a player that did not start with the round are shown without a handover chain
TEST(OrbitalRoundAuthority, ShowsPlayerOutsideRoundWithoutChain) {
  // When: player C, who did not start with the round, collects food without an order
  State observed = step(runningRound(), 1, {}, {FoodCollected{PlayerId{"Player C"}, Point{1, 1}, std::nullopt}});

  // Then: C's points are shown, without a chain or a next handover bonus
  round_authority::PlayerScore score = round_authority::view(observed).players.at(PlayerId{"Player C"});
  EXPECT_EQ(score.banked, 5);
  EXPECT_EQ(score.chain_length, 0);
  EXPECT_EQ(score.next_handover_bonus, 0);
}

TEST(OrbitalRoundAuthority, CountsDownStepsToTimeLimit) {
  // When: step 150 is observed
  auto [state, state_handovers, concluded] =
      round_authority::observeStep(runningRound(), StepId{150}, {}, {}, BOTH_ALIVE);

  // Then: 450 steps remain
  EXPECT_EQ(round_authority::view(state).steps_to_time_limit, 450);
}

/// @subsection conclusion

TEST(OrbitalRoundAuthority, KeepsRunningBeforeLastStep) {
  // When: step 599 is observed
  auto [state, state_handovers, concluded] =
      round_authority::observeStep(runningRound(), StepId{599}, {}, {}, BOTH_ALIVE);

  // Then: the round still runs
  EXPECT_FALSE(concluded.has_value());
  EXPECT_TRUE(round_authority::isRunning(state));
}

TEST(OrbitalRoundAuthority, ConcludesWithLastStep) {
  // When: the last step, 600, is observed
  auto [state, state_handovers, concluded] =
      round_authority::observeStep(runningRound(), pacing_policy::LAST_STEP, {}, {}, BOTH_ALIVE);

  // Then: the round concluded
  EXPECT_TRUE(concluded.has_value());
  EXPECT_FALSE(round_authority::isRunning(state));
}

TEST(OrbitalRoundAuthority, ConcludesWhenNoSnakeIsAlive) {
  // When: a step after which no snake is alive is observed
  auto [state, state_handovers, concluded] =
      round_authority::observeStep(runningRound(), StepId{25}, {}, {MutualBite{PLAYER_A, PLAYER_B}}, {});

  // Then: the round concluded early
  EXPECT_TRUE(concluded.has_value());
}

/// @brief The last step of the round still counts, including a completion it brings
TEST(OrbitalRoundAuthority, BanksCompletionOnFinalStepBeforeConclusion) {
  // Given: order F of A holds 20 points
  auto [state, state_handovers, first] = round_authority::observeStep(
      runningRound(),
      StepId{5},
      {},
      {FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{1}}, FoodCollected{PLAYER_A, Point{2, 1}, OrderNumber{1}}},
      BOTH_ALIVE);

  // When: F completes in the last step
  auto [final_state, final_state_handovers, concluded] =
      round_authority::observeStep(state,
                                   pacing_policy::LAST_STEP,
                                   {},
                                   {OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::COMPLETED, std::nullopt}},
                                   BOTH_ALIVE);

  // Then: A's 20 points count and A wins
  EXPECT_EQ(round_authority::view(final_state).players.at(PLAYER_A).banked, 20);
  EXPECT_EQ(concluded->result, (Result{PlayerId{PLAYER_A}}));
}

/// @brief Conclusion ends the round for an order still executing; the Scoring Policy drops its points then
TEST(OrbitalRoundAuthority, SettlesExecutingOrderAsEndedByRoundAtConclusion) {
  // Given: B has 10 banked points and A's executing order holds 20 points
  auto [state, state_handovers, first] =
      round_authority::observeStep(runningRound(),
                                   StepId{5},
                                   {},
                                   {FoodCollected{PLAYER_B, Point{3, 3}, std::nullopt},
                                    FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{1}},
                                    FoodCollected{PLAYER_A, Point{2, 1}, OrderNumber{1}}},
                                   BOTH_ALIVE);

  // When: the round concludes while A's order still executes
  auto [final_state, final_state_handovers, concluded] =
      round_authority::observeStep(state, pacing_policy::LAST_STEP, {}, {}, BOTH_ALIVE);

  // Then: A's held points are dropped and B wins
  EXPECT_EQ(round_authority::view(final_state).players.at(PLAYER_A).held, 0);
  EXPECT_EQ(concluded->result, (Result{PlayerId{PLAYER_B}}));
}

TEST(OrbitalRoundAuthority, DrawsOnEqualBankedScores) {
  // When: the round concludes with equal banked scores
  auto [state, state_handovers, concluded] =
      round_authority::observeStep(runningRound(), pacing_policy::LAST_STEP, {}, {}, BOTH_ALIVE);

  // Then: the result is a draw
  EXPECT_EQ(concluded->result, (Result{std::nullopt}));
}

/// @brief The Arena Authority's ROUND_ENDED events after conclusion must not change the final scores
TEST(OrbitalRoundAuthority, IgnoresStepsAfterConclusion) {
  // Given: a concluded round in which B leads
  auto [state, state_handovers, concluded] = round_authority::observeStep(
      runningRound(), pacing_policy::LAST_STEP, {}, {FoodCollected{PLAYER_B, Point{3, 3}, std::nullopt}}, BOTH_ALIVE);

  // When: further events are observed
  auto [later, later_handovers, again] =
      round_authority::observeStep(state,
                                   pacing_policy::LAST_STEP,
                                   {},
                                   {OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::ROUND_ENDED, std::nullopt},
                                    FoodCollected{PLAYER_A, Point{1, 1}, std::nullopt}},
                                   BOTH_ALIVE);

  // Then: nothing changes and no second conclusion is announced
  EXPECT_FALSE(again.has_value());
  EXPECT_EQ(round_authority::view(later).players.at(PLAYER_A).banked, 0);
  EXPECT_EQ(round_authority::view(later).result, (Result{PlayerId{PLAYER_B}}));
}

/// @subsection handover bonus
///
/// The Handover Authority decides the handovers and their bonus; the Round Authority banks the bonus it reports and
/// shows the bonus it holds. Opportunities come in steps 1, 21, 40, 59 and 77. A successor is sent at the first
/// opportunity at or after its predecessor's completion.

/// @brief The successor earns the bonus with its own completion, when it took over from a predecessor that completed
TEST(OrbitalRoundAuthority, AwardsBaseBonusWhenSuccessorCompletes) {
  // Given: 1 completed in step 15 and successor 2, submitted while 1 executed, executes
  State state = withSuccessorExecuting();

  // When: 2 completes
  State observed = step(std::move(state), 25, {}, {makeCompletedOrderEnded(2)});

  // Then: A banks the base handover bonus and the chain has one handover
  round_authority::PlayerScore score = round_authority::view(observed).players.at(PLAYER_A);
  EXPECT_EQ(score.banked, 10);
  EXPECT_EQ(score.chain_length, 1);
  EXPECT_EQ(score.next_handover_bonus, 20);
}

/// @brief The handover is decided when the successor takes over; its bonus is held until the successor completes
TEST(OrbitalRoundAuthority, HoldsBonusWhenSuccessorTakesOver) {
  // When: 1 completed and successor 2 has activated
  State state = withSuccessorExecuting();

  // Then: the chain has one handover, and its bonus is held, not yet banked
  round_authority::PlayerScore score = round_authority::view(state).players.at(PLAYER_A);
  EXPECT_EQ(score.chain_length, 1);
  EXPECT_EQ(score.held, 10);
  EXPECT_EQ(score.banked, 0);
}

/// @brief The successor's held points are its own: its handover bonus comes in addition to them
TEST(OrbitalRoundAuthority, BanksSuccessorPointsWithItsHandoverBonus) {
  // Given: successor 2 executes and collected food
  State state = step(withSuccessorExecuting(), 23, {}, {FoodCollected{PLAYER_A, Point{1, 1}, OrderNumber{2}}});

  // When: 2 completes
  State observed = step(std::move(state), 25, {}, {makeCompletedOrderEnded(2)});

  // Then: its food points and the handover bonus are banked
  EXPECT_EQ(round_authority::view(observed).players.at(PLAYER_A).banked, 10 + 10);
}

TEST(OrbitalRoundAuthority, BreaksChainAtConclusion) {
  // Given: the chain has one handover
  State state = withOneHandover();

  // When: the round concludes
  auto [observed, observed_handovers, concluded] =
      round_authority::observeStep(std::move(state), pacing_policy::LAST_STEP, {}, {}, BOTH_ALIVE);

  // Then: the earned bonus counts, and no chain is left
  round_authority::PlayerScore score = round_authority::view(observed).players.at(PLAYER_A);
  EXPECT_EQ(score.banked, 10);
  EXPECT_EQ(score.chain_length, 0);
}

/// @brief A handover bonus counts only when its order completes, which the end of the round prevents
TEST(OrbitalRoundAuthority, DropsHeldHandoverBonusAtConclusion) {
  // Given: successor 2 took over as a handover and still executes, holding its bonus
  State state = withSuccessorExecuting();

  // When: the round concludes
  auto [observed, observed_handovers, concluded] =
      round_authority::observeStep(std::move(state), pacing_policy::LAST_STEP, {}, {}, BOTH_ALIVE);

  // Then: the bonus is dropped and no chain is left
  round_authority::PlayerScore score = round_authority::view(observed).players.at(PLAYER_A);
  EXPECT_EQ(score.held, 0);
  EXPECT_EQ(score.banked, 0);
  EXPECT_EQ(score.chain_length, 0);
}

/// @subsection handovers reported

TEST(OrbitalRoundAuthority, ReportsHandoverWhenSuccessorTakesOver) {
  // Given: 1 executed from step 2 and completed in step 15; successor 2, submitted in step 10, was sent in step 21
  State state = std::get<0>(round_authority::observeTransmission(runningRound(), makeOrderTransmittedByA(1, 0, 1)));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = std::get<0>(round_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21)));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});

  // When: 2 activates in step 22
  auto [observed, handovers, concluded] =
      round_authority::observeStep(std::move(state), StepId{22}, {makeOrderActivated(2)}, {}, BOTH_ALIVE);

  // Then: the first handover of the chain is reported with its bonus
  EXPECT_EQ(handovers, (std::vector<round_authority::HandoverGranted>{{PLAYER_A, OrderNumber{2}, 1, 10}}));
}

/// @section round_authority::handoverOutlook

namespace {

// Round in which A's order 1 executes from step 2
State withOrderExecuting() {
  State state = std::get<0>(round_authority::observeTransmission(runningRound(), makeOrderTransmittedByA(1, 0, 1)));
  return step(std::move(state), 2, {makeOrderActivated(1)}, {});
}

}  // namespace

/// @brief A successor chosen now is sent at the first opportunity at or after the expected completion
TEST(OrbitalRoundAuthority, PromptsHandoverBeforeExpectedCompletion) {
  // When: the outlook is queried in step 5 while 1 is expected to complete at step 15
  round_authority::HandoverOutlook outlook = round_authority::handoverOutlook(
      withOrderExecuting(), PLAYER_A, {StepId{5}, StepId{15}, std::nullopt, false, false});

  // Then: A is prompted to choose now
  EXPECT_EQ(outlook, round_authority::HandoverOutlook::CHOOSE_NOW);
}

/// @brief Conclusion ends the chains, also when it comes before the end of the round's duration
TEST(OrbitalRoundAuthority, OffersNoHandoverAfterConclusion) {
  // Given: A's order 1 executes, and the round concluded in step 3 as no snake was alive any more
  State state = std::get<0>(round_authority::observeStep(withOrderExecuting(), StepId{3}, {}, {}, {}));

  // When: the outlook is queried in step 5 while 1 is expected to complete at step 15
  round_authority::HandoverOutlook outlook =
      round_authority::handoverOutlook(state, PLAYER_A, {StepId{5}, StepId{15}, std::nullopt, false, false});

  // Then: A is not prompted
  EXPECT_EQ(outlook, round_authority::HandoverOutlook::NONE);
}

/// @section round_authority::observeTransmission

namespace {

// Steps in which 1 executed from step 2 to step 15 and 2 from step 22 to step 25, with only 1's transmission known
State withSuccessorTransmissionUnknown() {
  State state = std::get<0>(round_authority::observeTransmission(runningRound(), makeOrderTransmittedByA(1, 0, 1)));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});
  return step(std::move(state), 25, {}, {makeCompletedOrderEnded(2)});
}

}  // namespace

TEST(OrbitalRoundAuthority, ReportsHandoverWhenSuccessorTransmissionIsLearnedLate) {
  // Given: 1 and 2 executed and completed before 2's transmission is known
  State state = withSuccessorTransmissionUnknown();

  // When: 2's transmission, submitted in step 10 and sent in step 21, is learned
  auto [observed, handovers] =
      round_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21));

  // Then: the handover is reported now
  EXPECT_EQ(handovers, (std::vector<round_authority::HandoverGranted>{{PLAYER_A, OrderNumber{2}, 1, 10}}));
}

/// @brief A player-local Order Selection Authority may synchronize its history after the Arena Authority reported the
/// completion
TEST(OrbitalRoundAuthority, BanksHandoverWhenSuccessorTransmissionIsLearnedLate) {
  // Given: 1 and 2 executed and completed before 2's transmission is known
  State state = withSuccessorTransmissionUnknown();

  // When: 2's transmission, submitted in step 10 and sent in step 21, is learned
  State observed =
      std::get<0>(round_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21)));

  // Then: the handover bonus is banked as if the transmission had been known in time
  round_authority::PlayerScore score = round_authority::view(observed).players.at(PLAYER_A);
  EXPECT_EQ(score.banked, 10);
  EXPECT_EQ(score.chain_length, 1);
}

TEST(OrbitalRoundAuthority, IgnoresTransmissionOfAnotherRound) {
  // Given: 1 and 2 executed and completed before 2's transmission is known
  State state = withSuccessorTransmissionUnknown();

  // When: a transmission of another round is learned
  State observed = std::get<0>(round_authority::observeTransmission(
      std::move(state),
      OrderTransmitted{RoundId{2}, OrderNumber{2}, PLAYER_A, Point{0, 0}, StepId{10}, StepId{21}, std::nullopt}));

  // Then: nothing is banked
  EXPECT_EQ(round_authority::view(observed).players.at(PLAYER_A).banked, 0);
}

/// @brief Final standings stay final, also for transmissions still on their way
TEST(OrbitalRoundAuthority, IgnoresTransmissionLearnedAfterConclusion) {
  // Given: 1 and 2 executed, and 2 completed on the final step before its transmission is known
  State state = std::get<0>(round_authority::observeTransmission(runningRound(), makeOrderTransmittedByA(1, 0, 1)));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});
  state = std::get<0>(round_authority::observeStep(
      std::move(state), pacing_policy::LAST_STEP, {}, {makeCompletedOrderEnded(2)}, BOTH_ALIVE));

  // When: 2's transmission is learned after conclusion
  State observed =
      std::get<0>(round_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21)));

  // Then: nothing is banked
  EXPECT_EQ(round_authority::view(observed).players.at(PLAYER_A).banked, 0);
}

/// @brief Synchronization may deliver the transmission of an order that executed in between last; the histories are
/// taken as they are delivered
TEST(OrbitalRoundAuthority, WithdrawsHandoverBonusWhenLateTransmissionRevealsOrderInBetween) {
  // Given: 1 executed until step 15, an order 3 not yet known executed from step 16 to step 19, then 2, submitted at
  //        step 10 and sent in step 21, executed from step 22 to step 25 and was banked as handing over from 1
  State state = std::get<0>(round_authority::observeTransmission(runningRound(), makeOrderTransmittedByA(1, 0, 1)));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = std::get<0>(round_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21)));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = step(std::move(state), 16, {makeOrderActivated(3)}, {});
  state = step(std::move(state), 19, {}, {makeCompletedOrderEnded(3)});
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});
  state = step(std::move(state), 25, {}, {makeCompletedOrderEnded(2)});

  // When: 3's transmission is learned, submitted in step 14
  State observed =
      std::get<0>(round_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(3, 14, 15)));

  // Then: 2's predecessor was 3, which was not executing when 2 was submitted, so the bonus banked before is withdrawn
  round_authority::PlayerScore score = round_authority::view(observed).players.at(PLAYER_A);
  EXPECT_EQ(score.banked, 0);
  EXPECT_EQ(score.chain_length, 0);
}

}  // namespace orbital
}  // namespace snake

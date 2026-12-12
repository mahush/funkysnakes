// Tests for the Orbital Handover Authority: the players' handover chains, their bonus and the handover prospect.

#include <gtest/gtest.h>

#include <set>
#include <tuple>
#include <vector>

#include "domain/orbital/handover_authority.hpp"

namespace snake {
namespace orbital {

namespace {

using handover_authority::HandoverGranted;
using handover_authority::HandoverProspect;
using handover_authority::ObservedStep;
using handover_authority::PlayerChain;
using handover_authority::State;
using scoring_policy::Bank;

constexpr RoundId ROUND{1};
const std::set<PlayerId> BOTH_ALIVE{PLAYER_A, PLAYER_B};

State startedChains() { return handover_authority::startChains({PLAYER_A, PLAYER_B}); }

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

// A step that both snakes survive
ObservedStep makeObservedStep(int at, const std::vector<ActivationOutcome>& activations, const ArenaEvents& events) {
  return ObservedStep{StepId{at}, activations, events, BOTH_ALIVE};
}

State step(State state, int at, const std::vector<ActivationOutcome>& activations, const ArenaEvents& events) {
  return std::get<0>(handover_authority::observeStep(std::move(state), makeObservedStep(at, activations, events)));
}

State learn(State state, const OrderTransmitted& transmitted) {
  return std::get<0>(handover_authority::observeTransmission(std::move(state), transmitted));
}

PlayerChain chainOfA(const State& state) { return handover_authority::view(state).players.at(PLAYER_A); }

// Chains in which A's order 1 executed from step 2 and completed in step 15, and successor 2, submitted in step 10
// while 1 executed and transmitted at the first opportunity after, step 21, activated in step 22
State withSuccessorExecuting() {
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 10, 21));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  return step(std::move(state), 22, {makeOrderActivated(2)}, {});
}

// Chains in which 1 handed over to 2, which completed in step 25: A's chain has one handover
State withOneHandover() { return step(withSuccessorExecuting(), 25, {}, {makeCompletedOrderEnded(2)}); }

}  // namespace

/// @section handover_authority::startChains

TEST(OrbitalHandoverAuthority, StartsEveryPlayerWithoutHandover) {
  // When: the chains of A and B start
  State state = startedChains();

  // Then: both have no handover, hold no bonus and would earn the base bonus with their first handover
  for (const PlayerId& player : {PlayerId{PLAYER_A}, PlayerId{PLAYER_B}}) {
    PlayerChain chain = handover_authority::view(state).players.at(player);
    EXPECT_EQ(chain.length, 0);
    EXPECT_EQ(chain.bonus_held, 0);
    EXPECT_EQ(chain.next_bonus, 10);
  }
}

/// @section handover_authority::observeStep
///
/// Opportunities come in steps 1, 21, 40, 59 and 77. A successor is sent at the first opportunity at or after its
/// predecessor's completion.

/// @subsection handover chain

/// @brief The successor earns the bonus with its own completion, when it took over from a predecessor that completed
TEST(OrbitalHandoverAuthority, BanksBaseBonusWhenSuccessorCompletes) {
  // Given: 1 completed in step 15 and successor 2, submitted while 1 executed, executes
  State state = withSuccessorExecuting();

  // When: 2 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(25, {}, {makeCompletedOrderEnded(2)}));

  // Then: A banks the base handover bonus and the chain has one handover
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, 10}}));
  EXPECT_EQ(chainOfA(observed).length, 1);
  EXPECT_EQ(chainOfA(observed).next_bonus, 20);
}

/// @brief The handover is decided when the successor takes over; its bonus is held until the successor completes
TEST(OrbitalHandoverAuthority, HoldsBonusWhenSuccessorTakesOver) {
  // Given: 1 executed from step 2 and completed in step 15; successor 2, submitted in step 10, was sent in step 21
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 10, 21));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});

  // When: 2 activates in step 22
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(22, {makeOrderActivated(2)}, {}));

  // Then: the chain has one handover, and its bonus is held, not yet banked
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).length, 1);
  EXPECT_EQ(chainOfA(observed).bonus_held, 10);
}

/// @brief A held handover bonus shares the fate of the successor's held food points
TEST(OrbitalHandoverAuthority, DropsHeldBonusWhenSuccessorFails) {
  // Given: successor 2 took over and holds the handover bonus
  State state = withSuccessorExecuting();

  // When: 2 ends eliminated
  auto [observed, granted, banked] = handover_authority::observeStep(
      std::move(state),
      makeObservedStep(23, {}, {OrderEnded{OrderNumber{2}, PLAYER_A, EndReason::ELIMINATED, std::nullopt}}));

  // Then: the bonus is dropped, not banked, and the chain is broken
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).bonus_held, 0);
  EXPECT_EQ(chainOfA(observed).length, 0);
}

/// @brief A takeover that is no handover breaks the chain at once, not only when that order ends
TEST(OrbitalHandoverAuthority, BreaksChainWhenOrderTakesOverWithoutHandover) {
  // Given: the chain has one handover; 3 was submitted in step 40, after that step's opportunity that followed 2's
  //        completion, and transmitted in step 59
  State state = learn(withOneHandover(), makeOrderTransmittedByA(3, 40, 59));

  // When: 3 activates
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(60, {makeOrderActivated(3)}, {}));

  // Then: the chain is broken while the earned bonus stays banked
  EXPECT_EQ(chainOfA(observed).length, 0);
  EXPECT_TRUE(banked.empty());
}

TEST(OrbitalHandoverAuthority, DoublesBonusForConsecutiveHandover) {
  // Given: 1 handed over to 2, which executed from step 22 to step 25; successor 3 was submitted in step 23,
  //        transmitted in step 40 and activated in step 41
  State state = learn(withSuccessorExecuting(), makeOrderTransmittedByA(3, 23, 40));
  state = step(std::move(state), 25, {}, {makeCompletedOrderEnded(2)});
  state = step(std::move(state), 41, {makeOrderActivated(3)}, {});

  // When: 3 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(45, {}, {makeCompletedOrderEnded(3)}));

  // Then: the second handover earns twice the base bonus
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, 20}}));
  EXPECT_EQ(chainOfA(observed).length, 2);
}

/// @brief The successor need not take over right away; driving straight in between is no reason to lose the handover
TEST(OrbitalHandoverAuthority, AwardsBonusAfterIdleGapBetweenPredecessorAndSuccessor) {
  // Given: 1 completed in step 5; successor 2, submitted in step 3, was transmitted in step 21 and activated at
  //        step 22
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = step(std::move(state), 5, {}, {makeCompletedOrderEnded(1)});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 3, 21));
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});

  // When: 2 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(25, {}, {makeCompletedOrderEnded(2)}));

  // Then: the handover counts
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, 10}}));
}

/// @brief The window reaches past the predecessor's arrival up to the opportunity that sends the successor
TEST(OrbitalHandoverAuthority, AwardsBonusToSuccessorSubmittedAfterCompletionBeforeOpportunity) {
  // Given: 1 completed in step 15; 2 was submitted in step 17, transmitted in step 21 and activated in step 22
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 17, 21));
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});

  // When: 2 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(25, {}, {makeCompletedOrderEnded(2)}));

  // Then: the handover counts
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, 10}}));
}

/// @brief Submitting too late: the first opportunity after the predecessor's completion has passed
TEST(OrbitalHandoverAuthority, DeniesHandoverToSuccessorSentAfterFirstOpportunityFromCompletion) {
  // Given: 1 completed in step 15; 2 was submitted in step 21, after that step's opportunity, transmitted in step 40
  //        and activated in step 41
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 21, 40));
  state = step(std::move(state), 41, {makeOrderActivated(2)}, {});

  // When: 2 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(45, {}, {makeCompletedOrderEnded(2)}));

  // Then: the completion is no handover
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).length, 0);
}

/// @brief The opportunity in a step comes after that step's completions, so it sends the successor in time
TEST(OrbitalHandoverAuthority, AwardsBonusToSuccessorSentAtOpportunityOfCompletionStep) {
  // Given: 1 completed in step 21; 2, submitted in step 15, was transmitted at that step's opportunity and activated
  //        in step 22
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = step(std::move(state), 21, {}, {makeCompletedOrderEnded(1)});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 15, 21));
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});

  // When: 2 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(25, {}, {makeCompletedOrderEnded(2)}));

  // Then: the handover counts
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, 10}}));
}

/// @brief A submission in the step of the activation was made after the step's movement, so the predecessor executed
/// then
TEST(OrbitalHandoverAuthority, AwardsBonusToSuccessorSubmittedInStepOfPredecessorActivation) {
  // Given: 1 activated in step 2 and completed in step 15; 2 was submitted in step 2, transmitted in step 21 and
  //        activated in step 22
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 2, 21));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});

  // When: 2 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(25, {}, {makeCompletedOrderEnded(2)}));

  // Then: the handover counts
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, 10}}));
}

/// @brief An order chosen after its predecessor was sent but before it activated follows it without interrupting;
/// still, it was not chosen while the predecessor executed
TEST(OrbitalHandoverAuthority, DeniesHandoverToSuccessorSubmittedBeforePredecessorActivated) {
  // Given: 1 was transmitted in step 1, activated in step 2 and completed in step 15; 2 was submitted in step 1,
  //        transmitted in step 21 and activated in step 22
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = learn(std::move(state), makeOrderTransmittedByA(2, 1, 21));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});

  // When: 2 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(25, {}, {makeCompletedOrderEnded(2)}));

  // Then: the completion is no handover
  EXPECT_TRUE(banked.empty());
}

/// @brief Changing one's mind about the successor costs its handover, even though only the last choice was sent
TEST(OrbitalHandoverAuthority, DeniesHandoverToSuccessorThatReplacedSelection) {
  // Given: 1 completed in step 15; successor 2 replaced selection 9 before it was transmitted, and executes
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = learn(std::move(state),
                OrderTransmitted{ROUND, OrderNumber{2}, PLAYER_A, Point{0, 0}, StepId{10}, StepId{21}, OrderNumber{9}});
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});

  // When: 2 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(25, {}, {makeCompletedOrderEnded(2)}));

  // Then: the completion is no handover
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).length, 0);
}

/// @brief The chain follows what executed: a second order submitted during the same predecessor follows the first
/// successor, during which it was not submitted
TEST(OrbitalHandoverAuthority, DeniesHandoverToSecondOrderSubmittedDuringSamePredecessor) {
  // Given: 1 handed over to 2, which completed in step 25; 3, submitted in step 12 while 1 executed, was transmitted
  //        at step 40 and activated in step 41
  State state = learn(withOneHandover(), makeOrderTransmittedByA(3, 12, 40));
  state = step(std::move(state), 41, {makeOrderActivated(3)}, {});

  // When: 3 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(45, {}, {makeCompletedOrderEnded(3)}));

  // Then: 3 earns nothing and the chain is broken
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).length, 0);
}

/// @brief A successor that activates too early interrupts instead of taking over, and cannot hand over later
TEST(OrbitalHandoverAuthority, BreaksChainWhenSuccessorInterruptsExecutingOrder) {
  // Given: the chain has one handover; 3 executes from step 41; 4, submitted in step 41 and transmitted in step 59,
  //        interrupted 3 at step 60
  State state = learn(withOneHandover(), makeOrderTransmittedByA(3, 25, 40));
  state = step(std::move(state), 41, {makeOrderActivated(3)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(4, 41, 59));
  state = step(std::move(state),
               60,
               {OrderActivated{OrderNumber{4}, PLAYER_A, OrderNumber{3}, {}}},
               {OrderEnded{OrderNumber{3}, PLAYER_A, EndReason::INTERRUPTED, OrderNumber{4}}});

  // When: 4 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(64, {}, {makeCompletedOrderEnded(4)}));

  // Then: the chain is broken and 4 earned nothing
  EXPECT_EQ(chainOfA(observed).length, 0);
  EXPECT_TRUE(banked.empty());
}

TEST(OrbitalHandoverAuthority, BreaksChainOnCompletionWithoutHandover) {
  // Given: the chain has one handover; 3 was submitted in step 40, after that step's opportunity that followed 2's
  //        completion, transmitted in step 59 and executes
  State state = learn(withOneHandover(), makeOrderTransmittedByA(3, 40, 59));
  state = step(std::move(state), 60, {makeOrderActivated(3)}, {});

  // When: 3 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(63, {}, {makeCompletedOrderEnded(3)}));

  // Then: no further bonus is banked and the chain is broken
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).length, 0);
  EXPECT_EQ(chainOfA(observed).next_bonus, 10);
}

TEST(OrbitalHandoverAuthority, BreaksChainWhenExecutingOrderIsEliminated) {
  // Given: the chain has one handover and 3 executes
  State state = learn(withOneHandover(), makeOrderTransmittedByA(3, 25, 40));
  state = step(std::move(state), 41, {makeOrderActivated(3)}, {});

  // When: A's snake dies while executing 3
  State observed =
      step(std::move(state), 42, {}, {OrderEnded{OrderNumber{3}, PLAYER_A, EndReason::ELIMINATED, std::nullopt}});

  // Then: the chain is broken
  EXPECT_EQ(chainOfA(observed).length, 0);
}

/// @brief A snake can die between orders, right after a handover; no order ending is reported then
TEST(OrbitalHandoverAuthority, BreaksChainWhenSnakeDiesWithoutExecutingOrder) {
  // Given: the chain has one handover and no order executes
  State state = withOneHandover();

  // When: A's snake dies in the next step
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), ObservedStep{StepId{26}, {}, {}, {PLAYER_B}});

  // Then: the chain is broken, while the earned bonus stays banked
  EXPECT_EQ(chainOfA(observed).length, 0);
  EXPECT_TRUE(banked.empty());
}

/// @brief A rejected order never executed: it neither breaks the chain nor becomes anyone's predecessor
TEST(OrbitalHandoverAuthority, PassesOverRejectedOrderInChain) {
  // Given: the chain has one handover; 3 executes from step 41 to step 63; 4 was rejected in step 60; 5, submitted at
  //        step 59 while 3 executed, was transmitted in step 77 and activated in step 78
  State state = learn(withOneHandover(), makeOrderTransmittedByA(3, 23, 40));
  state = step(std::move(state), 41, {makeOrderActivated(3)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(4, 41, 59));
  state = step(std::move(state), 60, {OrderRejected{OrderNumber{4}, PLAYER_A, RejectionReason::TARGET_OFF_BOARD}}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(5, 59, 77));
  state = step(std::move(state), 63, {}, {makeCompletedOrderEnded(3)});
  state = step(std::move(state), 78, {makeOrderActivated(5)}, {});

  // When: 5 completes
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(80, {}, {makeCompletedOrderEnded(5)}));

  // Then: 3 and 5 both handed over, so the chain has three handovers and 5 earns the third bonus
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, 40}}));
  EXPECT_EQ(chainOfA(observed).length, 3);
}

/// @subsection events the Arena Authority does not report
///
/// The chain defines a result for them too: only an executing order ends, and an elimination ends the executing order.

/// @brief Only an executing order ends; the ending of another order changes nothing
TEST(OrbitalHandoverAuthority, KeepsChainOnEndingOfOrderThatIsNotExecuting) {
  // Given: the chain has one handover; 3 is transmitted but never activated
  State state = learn(withOneHandover(), makeOrderTransmittedByA(3, 25, 40));

  // When: an interruption of 3 is reported in step 30
  State observed =
      step(std::move(state), 30, {}, {OrderEnded{OrderNumber{3}, PLAYER_A, EndReason::INTERRUPTED, std::nullopt}});

  // Then: the chain keeps its handover
  EXPECT_EQ(chainOfA(observed).length, 1);
  EXPECT_EQ(chainOfA(observed).next_bonus, 20);
}

/// @brief A snake that dies ends its executing order as eliminated, which drops the bonus held for that order
TEST(OrbitalHandoverAuthority, DropsHeldBonusWhenSnakeDiesWithoutReportedEnding) {
  // Given: successor 2 took over and holds the handover bonus
  State state = withSuccessorExecuting();

  // When: A's snake dies in step 23 without an ending of 2
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), ObservedStep{StepId{23}, {}, {}, {PLAYER_B}});

  // Then: the bonus is dropped, not banked, and the chain is broken
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).bonus_held, 0);
  EXPECT_EQ(chainOfA(observed).length, 0);
}

/// @subsection handovers reported

TEST(OrbitalHandoverAuthority, ReportsHandoverWhenSuccessorTakesOver) {
  // Given: 1 executed from step 2 and completed in step 15; successor 2, submitted in step 10, was sent in step 21
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 10, 21));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});

  // When: 2 activates in step 22
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(22, {makeOrderActivated(2)}, {}));

  // Then: the first handover of the chain is reported with its bonus
  EXPECT_EQ(granted, (std::vector<HandoverGranted>{{PLAYER_A, OrderNumber{2}, 1, 10}}));
}

/// @brief A player's chain follows only that player's orders, also where another player's order has the same number
TEST(OrbitalHandoverAuthority, ReportsNoHandoverForOtherPlayersOrderWithSameNumber) {
  // Given: 1 executed from step 2 and completed in step 15; successor 2, submitted in step 10, was sent in step 21
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 10, 21));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});

  // When: B's order 2 activates in step 22
  auto [observed, granted, banked] = handover_authority::observeStep(
      std::move(state), makeObservedStep(22, {OrderActivated{OrderNumber{2}, PLAYER_B, std::nullopt, {}}}, {}));

  // Then: no handover is reported
  EXPECT_TRUE(granted.empty());
}

TEST(OrbitalHandoverAuthority, ReportsNoHandoverForInterruption) {
  // Given: A's order 1 executes and successor 2 was sent before 1 arrived
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 1, 21));

  // When: 2 activates over 1 at step 22
  auto [observed, granted, banked] = handover_authority::observeStep(
      std::move(state), makeObservedStep(22, {OrderActivated{OrderNumber{2}, PLAYER_A, OrderNumber{1}, {}}}, {}));

  // Then: no handover is reported
  EXPECT_TRUE(granted.empty());
}

/// @section handover_authority::observeTransmission

namespace {

// Steps in which 1 executed from step 2 to step 15 and 2 from step 22 to step 25, with only 1's transmission known
State withSuccessorTransmissionUnknown() {
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});
  return step(std::move(state), 25, {}, {makeCompletedOrderEnded(2)});
}

}  // namespace

TEST(OrbitalHandoverAuthority, ReportsHandoverWhenSuccessorTransmissionIsLearnedLate) {
  // Given: 1 and 2 executed and completed before 2's transmission is known
  State state = withSuccessorTransmissionUnknown();

  // When: 2's transmission, submitted in step 10 and sent in step 21, is learned
  auto [observed, granted, banked] =
      handover_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21));

  // Then: the handover is reported now
  EXPECT_EQ(granted, (std::vector<HandoverGranted>{{PLAYER_A, OrderNumber{2}, 1, 10}}));
}

/// @brief A player-local Order Selection Authority may synchronize its history after the Arena Authority reported the
/// completion
TEST(OrbitalHandoverAuthority, BanksHandoverWhenSuccessorTransmissionIsLearnedLate) {
  // Given: 1 and 2 executed and completed before 2's transmission is known
  State state = withSuccessorTransmissionUnknown();

  // When: 2's transmission, submitted in step 10 and sent in step 21, is learned
  auto [observed, granted, banked] =
      handover_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21));

  // Then: the handover bonus is banked as if the transmission had been known in time
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, 10}}));
  EXPECT_EQ(chainOfA(observed).length, 1);
}

TEST(OrbitalHandoverAuthority, BanksLateTransmissionOnlyOnce) {
  // Given: 2's late transmission was learned and banked
  State state = learn(withSuccessorTransmissionUnknown(), makeOrderTransmittedByA(2, 10, 21));

  // When: the same transmission is learned again
  auto [observed, granted, banked] =
      handover_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21));

  // Then: the bonus is not banked twice
  EXPECT_TRUE(banked.empty());
}

/// @brief Synchronization may deliver the transmission of an order that executed in between last; the histories are
/// taken as they are delivered
TEST(OrbitalHandoverAuthority, WithdrawsHandoverBonusWhenLateTransmissionRevealsOrderInBetween) {
  // Given: 1 executed until step 15, an order 3 not yet known executed from step 16 to step 19, then 2, submitted at
  //        step 10 and sent in step 21, executed from step 22 to step 25 and was banked as handing over from 1
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 2, {makeOrderActivated(1)}, {});
  state = learn(std::move(state), makeOrderTransmittedByA(2, 10, 21));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});
  state = step(std::move(state), 16, {makeOrderActivated(3)}, {});
  state = step(std::move(state), 19, {}, {makeCompletedOrderEnded(3)});
  state = step(std::move(state), 22, {makeOrderActivated(2)}, {});
  state = step(std::move(state), 25, {}, {makeCompletedOrderEnded(2)});

  // When: 3's transmission is learned, submitted in step 14
  auto [observed, granted, banked] =
      handover_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(3, 14, 15));

  // Then: 2's predecessor was 3, which was not executing when 2 was submitted, so the bonus banked before is withdrawn
  EXPECT_EQ(banked, (std::vector<Bank>{{PLAYER_A, -10}}));
  EXPECT_EQ(chainOfA(observed).length, 0);
}

/// @brief Resending must not move a submission in time; its first record is the domain fact
TEST(OrbitalHandoverAuthority, KeepsFirstSubmissionStepOfAnOrder) {
  // Given: 2's transmission with a submission at step 1, before 1 activated in step 2, was learned
  State state = learn(withSuccessorTransmissionUnknown(), makeOrderTransmittedByA(2, 1, 21));

  // When: a record for order 2 with a later submission step is learned
  auto [observed, granted, banked] =
      handover_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21));

  // Then: the first step counts, so the completion stays no handover
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).length, 0);
}

TEST(OrbitalHandoverAuthority, IgnoresTransmissionOfPlayerWithoutChain) {
  // Given: the chains of A and B started
  State state = startedChains();

  // When: a transmission of player C is learned
  auto [observed, granted, banked] = handover_authority::observeTransmission(
      std::move(state),
      OrderTransmitted{ROUND, OrderNumber{1}, PlayerId{"Player C"}, Point{0, 0}, StepId{0}, StepId{1}, std::nullopt});

  // Then: C gets no chain
  EXPECT_EQ(handover_authority::view(observed).players.count(PlayerId{"Player C"}), 0U);
}

/// @section handover_authority::endChains

TEST(OrbitalHandoverAuthority, BreaksChainAtEnd) {
  // Given: the chain has one handover
  State state = withOneHandover();

  // When: the chains end
  State ended = std::get<0>(handover_authority::endChains(std::move(state)));

  // Then: no chain is left
  EXPECT_EQ(chainOfA(ended).length, 0);
}

/// @brief A handover bonus counts only when its order completes, which the end of the chains prevents
TEST(OrbitalHandoverAuthority, DropsHeldHandoverBonusAtEnd) {
  // Given: successor 2 took over as a handover and still executes, holding its bonus
  State state = withSuccessorExecuting();

  // When: the chains end
  auto [ended, banked] = handover_authority::endChains(std::move(state));

  // Then: the bonus is dropped, not banked
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(ended).bonus_held, 0);
}

/// @brief Ended chains are final, also for a completion observed afterwards
TEST(OrbitalHandoverAuthority, IgnoresStepsAfterEnd) {
  // Given: successor 2 took over as a handover, and the chains ended
  State state = std::get<0>(handover_authority::endChains(withSuccessorExecuting()));

  // When: 2's completion is observed
  auto [observed, granted, banked] =
      handover_authority::observeStep(std::move(state), makeObservedStep(25, {}, {makeCompletedOrderEnded(2)}));

  // Then: nothing is banked and no chain is left
  EXPECT_TRUE(banked.empty());
  EXPECT_EQ(chainOfA(observed).length, 0);
}

/// @brief Ended chains are final, also for transmissions still on their way
TEST(OrbitalHandoverAuthority, IgnoresTransmissionAfterEnd) {
  // Given: 1 and 2 executed and completed before 2's transmission is known, and the chains ended
  State state = std::get<0>(handover_authority::endChains(withSuccessorTransmissionUnknown()));

  // When: 2's transmission is learned
  auto [observed, granted, banked] =
      handover_authority::observeTransmission(std::move(state), makeOrderTransmittedByA(2, 10, 21));

  // Then: no handover is counted
  EXPECT_TRUE(granted.empty());
  EXPECT_TRUE(banked.empty());
}

/// @section handover_authority::handoverProspect

namespace {

// Chains in which A's order 1 executes from step 2
State withOrderExecuting() {
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  return step(std::move(state), 2, {makeOrderActivated(1)}, {});
}

// Chains in which A's order 1 executed from step 2 and completed in step 15; the next opportunity comes at step 21
State withOrderCompleted() { return step(withOrderExecuting(), 15, {}, {makeCompletedOrderEnded(1)}); }

}  // namespace

/// @brief A successor chosen now is sent at the first opportunity at or after the expected completion
TEST(OrbitalHandoverAuthority, PromptsHandoverBeforeExpectedCompletion) {
  // When: the prospect is queried in step 5 while 1 is expected to complete at step 15
  HandoverProspect prospect = handover_authority::handoverProspect(
      withOrderExecuting(), PLAYER_A, {StepId{5}, StepId{15}, std::nullopt, false, false});

  // Then: A is prompted to choose now
  EXPECT_EQ(prospect, HandoverProspect::CHOOSE_NOW);
}

/// @brief After the arrival a successor still hands over until the opportunity that would send it
TEST(OrbitalHandoverAuthority, KeepsHandoverPromptAfterCompletionUntilOpportunity) {
  // When: the prospect is queried in step 17, after 1 completed and before the opportunity at step 21
  HandoverProspect prospect = handover_authority::handoverProspect(
      withOrderCompleted(), PLAYER_A, {StepId{17}, std::nullopt, std::nullopt, false, false});

  // Then: A is still prompted
  EXPECT_EQ(prospect, HandoverProspect::CHOOSE_NOW);
}

/// @brief A completion stays open only until the opportunity after it; a choice made later cannot hand over
TEST(OrbitalHandoverAuthority, ClosesHandoverPromptAtOpportunityAfterCompletion) {
  // When: the prospect is queried in step 30, after the opportunity at step 21
  HandoverProspect prospect = handover_authority::handoverProspect(
      withOrderCompleted(), PLAYER_A, {StepId{30}, std::nullopt, std::nullopt, false, false});

  // Then: A is not prompted
  EXPECT_EQ(prospect, HandoverProspect::NONE);
}

TEST(OrbitalHandoverAuthority, OffersNoHandoverAfterInterruption) {
  // Given: A's order 1 was interrupted in step 22
  State state = step(
      withOrderExecuting(), 22, {}, {OrderEnded{OrderNumber{1}, PLAYER_A, EndReason::INTERRUPTED, OrderNumber{2}}});

  // When: the prospect is queried in step 23
  HandoverProspect prospect =
      handover_authority::handoverProspect(state, PLAYER_A, {StepId{23}, std::nullopt, std::nullopt, false, false});

  // Then: A is not prompted
  EXPECT_EQ(prospect, HandoverProspect::NONE);
}

/// @brief A successor chosen in the window is shown as ready, so the player knows not to change it
TEST(OrbitalHandoverAuthority, ShowsSuccessorReadyForQualifyingSelection) {
  // When: the prospect is queried in step 5 with a selection submitted then
  HandoverProspect prospect = handover_authority::handoverProspect(
      withOrderExecuting(), PLAYER_A, {StepId{5}, StepId{15}, StepId{5}, false, false});

  // Then: the successor is ready
  EXPECT_EQ(prospect, HandoverProspect::SUCCESSOR_READY);
}

/// @brief Changing one's mind costs the handover, as for a counted handover
TEST(OrbitalHandoverAuthority, PromisesNoHandoverForReplacingSelection) {
  // When: the prospect is queried with a selection that replaced another
  HandoverProspect prospect = handover_authority::handoverProspect(
      withOrderExecuting(), PLAYER_A, {StepId{5}, StepId{15}, StepId{5}, true, false});

  // Then: no handover is promised
  EXPECT_EQ(prospect, HandoverProspect::NONE);
}

/// @brief The predecessor's observed activation counts, not an estimate of it
TEST(OrbitalHandoverAuthority, PromisesNoHandoverForSelectionBeforePredecessorActivated) {
  // When: the prospect is queried with a selection submitted in step 1, before 1 activated in step 2
  HandoverProspect prospect = handover_authority::handoverProspect(
      withOrderExecuting(), PLAYER_A, {StepId{5}, StepId{15}, StepId{1}, false, false});

  // Then: no handover is promised
  EXPECT_EQ(prospect, HandoverProspect::NONE);
}

/// @brief A transmitted order takes over next; whatever is chosen now follows that order
TEST(OrbitalHandoverAuthority, PromisesNoHandoverWhileTransmittedOrderWaits) {
  // When: the prospect is queried while a transmitted order waits for activation
  HandoverProspect prospect = handover_authority::handoverProspect(
      withOrderExecuting(), PLAYER_A, {StepId{5}, StepId{15}, std::nullopt, false, true});

  // Then: no handover is promised
  EXPECT_EQ(prospect, HandoverProspect::NONE);
}

/// @brief The last opportunity of the round is in step 599; a choice made after it is never transmitted
TEST(OrbitalHandoverAuthority, PromisesNoHandoverWhoseTransmissionFallsAfterRoundEnd) {
  // When: the prospect is queried in step 599 while the executing order is expected to complete in step 600
  HandoverProspect prospect = handover_authority::handoverProspect(
      withOrderExecuting(), PLAYER_A, {StepId{599}, StepId{600}, std::nullopt, false, false});

  // Then: no handover is promised
  EXPECT_EQ(prospect, HandoverProspect::NONE);
}

/// @brief Only a completed order that executed opens a handover; the Arena Authority reports no other completion
TEST(OrbitalHandoverAuthority, OffersNoHandoverAfterCompletionOfOrderThatNeverExecuted) {
  // Given: A's order 1 is transmitted, never activated, and reported completed in step 15
  State state = learn(startedChains(), makeOrderTransmittedByA(1, 0, 1));
  state = step(std::move(state), 15, {}, {makeCompletedOrderEnded(1)});

  // When: the prospect is queried in step 17, before the opportunity at step 21
  HandoverProspect prospect =
      handover_authority::handoverProspect(state, PLAYER_A, {StepId{17}, std::nullopt, std::nullopt, false, false});

  // Then: A is not prompted
  EXPECT_EQ(prospect, HandoverProspect::NONE);
}

TEST(OrbitalHandoverAuthority, OffersNoHandoverAfterEnd) {
  // Given: A's order 1 executes, and the chains ended
  State state = std::get<0>(handover_authority::endChains(withOrderExecuting()));

  // When: the prospect is queried in step 5 while 1 is expected to complete at step 15
  HandoverProspect prospect =
      handover_authority::handoverProspect(state, PLAYER_A, {StepId{5}, StepId{15}, std::nullopt, false, false});

  // Then: A is not prompted
  EXPECT_EQ(prospect, HandoverProspect::NONE);
}

}  // namespace orbital
}  // namespace snake

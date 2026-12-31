#include <gtest/gtest.h>

#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "platform/orbital/phone_fact_reception_authority.hpp"

namespace snake {
namespace orbital {
namespace platform {

using phone_fact_reception_authority::DiscardedTransmission;
using phone_fact_reception_authority::LateTransmission;
using phone_fact_reception_authority::Rejection;
using phone_fact_reception_authority::State;
using phone_fact_reception_authority::SupersededTransmission;

namespace {

// A transmission, submitted one step before the opportunity that sent it
OrderTransmitted makeTransmission(const PlayerId& player, OrderNumber order, StepId transmitted_at) {
  return OrderTransmitted{
      RoundId{1}, order, player, Point{order.value, 7}, StepId{transmitted_at.value - 1}, transmitted_at, std::nullopt};
}

// The order a transmission carries
Order orderOf(const OrderTransmitted& transmitted) {
  return Order{transmitted.round, transmitted.order, transmitted.player, transmitted.target};
}

// Reception of the round after the given transmissions arrived
State makeReception(const std::vector<OrderTransmitted>& transmissions) {
  State state = phone_fact_reception_authority::startRound(phone_fact_reception_authority::initial());
  for (const OrderTransmitted& transmitted : transmissions) {
    state = std::get<State>(phone_fact_reception_authority::receive(std::move(state), transmitted));
  }
  return state;
}

// Reception after a further transmission arrived
State receiveAnother(State state, const OrderTransmitted& transmitted) {
  return std::get<State>(phone_fact_reception_authority::receive(std::move(state), transmitted));
}

// Reception after the orders for a step were taken
State afterOrdersTaken(State state, StepId step) {
  return std::get<State>(phone_fact_reception_authority::takeOrdersForStep(std::move(state), step));
}

}  // namespace

/// @section phone_fact_reception_authority::receive

TEST(PhoneFactReceptionAuthority, KeepsReceivedTransmissionWaiting) {
  // Given: the round started
  State started = phone_fact_reception_authority::startRound(phone_fact_reception_authority::initial());

  // When: a transmission of player A arrives
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  auto [state, rejection] = phone_fact_reception_authority::receive(std::move(started), fourth);

  // Then: it is received and waits
  EXPECT_EQ(rejection, std::nullopt);
  EXPECT_EQ(phone_fact_reception_authority::waiting(state), std::vector<OrderTransmitted>{fourth});
}

/// @brief An order is identified by its player and its number
TEST(PhoneFactReceptionAuthority, ReceivesSameOrderNumberOfBothPlayers) {
  // Given: order 4 of player A waits
  const OrderTransmitted of_a = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  State state = makeReception({of_a});

  // When: order 4 of player B arrives
  const OrderTransmitted of_b = makeTransmission(PLAYER_B, OrderNumber{4}, StepId{21});
  auto [next_state, rejection] = phone_fact_reception_authority::receive(state, of_b);

  // Then: both wait
  EXPECT_EQ(rejection, std::nullopt);
  EXPECT_EQ(phone_fact_reception_authority::waiting(next_state), (std::vector<OrderTransmitted>{of_a, of_b}));
}

TEST(PhoneFactReceptionAuthority, RejectsTransmissionBeforeStart) {
  // When: a transmission arrives before the round started
  auto [state, rejection] = phone_fact_reception_authority::receive(
      phone_fact_reception_authority::initial(), makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21}));

  // Then: it is rejected and does not wait
  EXPECT_EQ(rejection, Rejection::ROUND_NOT_STARTED);
  EXPECT_TRUE(phone_fact_reception_authority::waiting(state).empty());
}

TEST(PhoneFactReceptionAuthority, RejectsTransmissionAfterConclusion) {
  // Given: the round concluded
  auto [state, discarded] = phone_fact_reception_authority::conclude(
      phone_fact_reception_authority::startRound(phone_fact_reception_authority::initial()));

  // When: a transmission arrives
  auto [next_state, rejection] =
      phone_fact_reception_authority::receive(state, makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21}));

  // Then: it is rejected and does not wait
  EXPECT_EQ(rejection, Rejection::ROUND_CONCLUDED);
  EXPECT_TRUE(phone_fact_reception_authority::waiting(next_state).empty());
}

/// @section phone_fact_reception_authority::startRound

/// @brief A reception plays one round: a concluded reception does not run again
TEST(PhoneFactReceptionAuthority, KeepsConclusionOnRepeatedStart) {
  // Given: the round started and concluded
  auto [concluded, discarded] = phone_fact_reception_authority::conclude(
      phone_fact_reception_authority::startRound(phone_fact_reception_authority::initial()));

  // When: the reception is started again and a transmission arrives
  auto [state, rejection] =
      phone_fact_reception_authority::receive(phone_fact_reception_authority::startRound(std::move(concluded)),
                                              makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21}));

  // Then: it is still rejected as after the conclusion
  EXPECT_EQ(rejection, Rejection::ROUND_CONCLUDED);
  EXPECT_TRUE(phone_fact_reception_authority::waiting(state).empty());
}

TEST(PhoneFactReceptionAuthority, KeepsWaitingTransmissionsOnRepeatedStart) {
  // Given: the round started and a transmission waits
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  State state = makeReception({fourth});

  // When: the reception is started again
  state = phone_fact_reception_authority::startRound(std::move(state));

  // Then: the transmission still waits
  EXPECT_EQ(phone_fact_reception_authority::waiting(state), std::vector<OrderTransmitted>{fourth});
}

/// @section phone_fact_reception_authority::receive(OrderSubmitted)

TEST(PhoneFactReceptionAuthority, ReceivesSubmissionRecordWhileRoundRuns) {
  // Given: the round started
  State state = phone_fact_reception_authority::startRound(phone_fact_reception_authority::initial());

  // When: a submission record arrives
  std::optional<Rejection> rejection = phone_fact_reception_authority::receive(
      state, OrderSubmitted{RoundId{1}, OrderNumber{4}, PLAYER_A, Point{4, 7}, StepId{20}, std::nullopt});

  // Then: it takes effect
  EXPECT_EQ(rejection, std::nullopt);
}

TEST(PhoneFactReceptionAuthority, RejectsSubmissionRecordBeforeStart) {
  // When: a submission record arrives before the round started
  std::optional<Rejection> rejection = phone_fact_reception_authority::receive(
      phone_fact_reception_authority::initial(),
      OrderSubmitted{RoundId{1}, OrderNumber{4}, PLAYER_A, Point{4, 7}, StepId{20}, std::nullopt});

  // Then: it takes no effect
  EXPECT_EQ(rejection, Rejection::ROUND_NOT_STARTED);
}

/// @brief A phone that learns of the conclusion late may still forward a submission record
TEST(PhoneFactReceptionAuthority, RejectsSubmissionRecordAfterConclusion) {
  // Given: the round concluded
  auto [state, discarded] = phone_fact_reception_authority::conclude(
      phone_fact_reception_authority::startRound(phone_fact_reception_authority::initial()));

  // When: a submission record arrives
  std::optional<Rejection> rejection = phone_fact_reception_authority::receive(
      state, OrderSubmitted{RoundId{1}, OrderNumber{4}, PLAYER_A, Point{4, 7}, StepId{20}, std::nullopt});

  // Then: it takes no effect
  EXPECT_EQ(rejection, Rejection::ROUND_CONCLUDED);
}

/// @section phone_fact_reception_authority::takeOrdersForStep

TEST(PhoneFactReceptionAuthority, HandsOverOrderForItsScheduledStep) {
  // Given: a transmission of step 21 arrived
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  State state = makeReception({fourth});

  // When: the orders for step 22 are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{22});

  // Then: the order is taken without a deviation, and waits no longer
  EXPECT_EQ(orders, (std::vector<Order>{orderOf(fourth)}));
  EXPECT_TRUE(late.empty());
  EXPECT_TRUE(superseded.empty());
  EXPECT_TRUE(phone_fact_reception_authority::waiting(next_state).empty());
}

/// @brief A phone whose clock runs ahead sends before the step of the opportunity has run
TEST(PhoneFactReceptionAuthority, KeepsEarlyOrderWaiting) {
  // Given: a transmission of step 21 arrived before step 21 ran
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  State state = makeReception({fourth});

  // When: the orders for step 21 are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{21});

  // Then: the order keeps waiting
  EXPECT_EQ(orders, std::vector<Order>{});
  EXPECT_TRUE(late.empty());
  EXPECT_TRUE(superseded.empty());
  EXPECT_EQ(phone_fact_reception_authority::waiting(next_state), std::vector<OrderTransmitted>{fourth});
}

TEST(PhoneFactReceptionAuthority, HandsOverLateOrderForNextStepAsDeviation) {
  // Given: a transmission of step 21 arrived after step 22 ran
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  State state = receiveAnother(afterOrdersTaken(makeReception({}), StepId{22}), fourth);

  // When: the orders for step 23 are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{23});

  // Then: the order is taken and reported as late
  EXPECT_EQ(orders, (std::vector<Order>{orderOf(fourth)}));
  EXPECT_EQ(late, (std::vector<LateTransmission>{LateTransmission{fourth, StepId{23}}}));
  EXPECT_TRUE(superseded.empty());
}

/// @brief A late order must not delay a punctual one
TEST(PhoneFactReceptionAuthority, SupersedesLateOrderByNewerPunctualOne) {
  // Given: a late transmission of step 21 and a punctual one of step 24 arrived
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  const OrderTransmitted fifth = makeTransmission(PLAYER_A, OrderNumber{5}, StepId{24});
  State state = receiveAnother(receiveAnother(afterOrdersTaken(makeReception({}), StepId{24}), fourth), fifth);

  // When: the orders for step 25 are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{25});

  // Then: the newer order is taken, and the late one is superseded and waits no longer
  EXPECT_EQ(orders, (std::vector<Order>{orderOf(fifth)}));
  EXPECT_TRUE(late.empty());
  EXPECT_EQ(superseded,
            (std::vector<SupersededTransmission>{SupersededTransmission{fourth, OrderNumber{5}, StepId{25}}}));
  EXPECT_TRUE(phone_fact_reception_authority::waiting(next_state).empty());
}

TEST(PhoneFactReceptionAuthority, HandsOverNewestOfSeveralLateOrders) {
  // Given: three transmissions arrived late, in the order they were sent
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  const OrderTransmitted fifth = makeTransmission(PLAYER_A, OrderNumber{5}, StepId{24});
  const OrderTransmitted sixth = makeTransmission(PLAYER_A, OrderNumber{6}, StepId{27});
  State state = afterOrdersTaken(makeReception({}), StepId{28});
  state = receiveAnother(std::move(state), fourth);
  state = receiveAnother(std::move(state), fifth);
  state = receiveAnother(std::move(state), sixth);

  // When: the orders for step 29 are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{29});

  // Then: the newest is taken as late, and the others are superseded by it
  EXPECT_EQ(orders, (std::vector<Order>{orderOf(sixth)}));
  EXPECT_EQ(late, (std::vector<LateTransmission>{LateTransmission{sixth, StepId{29}}}));
  EXPECT_EQ(superseded,
            (std::vector<SupersededTransmission>{SupersededTransmission{fourth, OrderNumber{6}, StepId{29}},
                                                 SupersededTransmission{fifth, OrderNumber{6}, StepId{29}}}));
}

TEST(PhoneFactReceptionAuthority, HandsOverNewerOrderAfterOlderOne) {
  // Given: order 4 was taken, and order 5 arrived in time
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  const OrderTransmitted fifth = makeTransmission(PLAYER_A, OrderNumber{5}, StepId{24});
  State state = receiveAnother(afterOrdersTaken(makeReception({fourth}), StepId{22}), fifth);

  // When: the orders for step 25 are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{25});

  // Then: order 5 is taken without a deviation
  EXPECT_EQ(orders, (std::vector<Order>{orderOf(fifth)}));
  EXPECT_TRUE(late.empty());
  EXPECT_TRUE(superseded.empty());
}

TEST(PhoneFactReceptionAuthority, HandsOverLateOrderBeforeNewerOneIsDue) {
  // Given: a late order and an early newer one arrived
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  const OrderTransmitted fifth = makeTransmission(PLAYER_A, OrderNumber{5}, StepId{24});
  State state = receiveAnother(receiveAnother(afterOrdersTaken(makeReception({}), StepId{22}), fourth), fifth);

  // When: the orders for step 23 are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{23});

  // Then: the late order is taken, and the newer one keeps waiting
  EXPECT_EQ(orders, (std::vector<Order>{orderOf(fourth)}));
  EXPECT_EQ(late, (std::vector<LateTransmission>{LateTransmission{fourth, StepId{23}}}));
  EXPECT_TRUE(superseded.empty());
  EXPECT_EQ(phone_fact_reception_authority::waiting(next_state), std::vector<OrderTransmitted>{fifth});
}

/// @brief A player's orders never take the place of the other player's
TEST(PhoneFactReceptionAuthority, HandsOverOrdersOfBothPlayers) {
  // Given: order 4 of player B and order 9 of player A arrived for the same step
  const OrderTransmitted of_a = makeTransmission(PLAYER_A, OrderNumber{9}, StepId{21});
  const OrderTransmitted of_b = makeTransmission(PLAYER_B, OrderNumber{4}, StepId{21});
  State state = makeReception({of_b, of_a});

  // When: the orders for their step are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{22});

  // Then: both are taken, ordered by player
  EXPECT_EQ(orders, (std::vector<Order>{orderOf(of_a), orderOf(of_b)}));
  EXPECT_TRUE(late.empty());
  EXPECT_TRUE(superseded.empty());
}

TEST(PhoneFactReceptionAuthority, HandsOverOrderOnce) {
  // Given: a transmission was taken for step 22
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  State state = afterOrdersTaken(makeReception({fourth}), StepId{22});

  // When: the orders for step 23 are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{23});

  // Then: nothing is taken
  EXPECT_EQ(orders, std::vector<Order>{});
  EXPECT_TRUE(late.empty());
  EXPECT_TRUE(superseded.empty());
}

/// @section phone_fact_reception_authority::conclude

/// @brief An order never disappears unreported
TEST(PhoneFactReceptionAuthority, DiscardsWaitingOrdersAtConclusion) {
  // Given: an early transmission of each player waits
  const OrderTransmitted of_a = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  const OrderTransmitted of_b = makeTransmission(PLAYER_B, OrderNumber{2}, StepId{21});
  State state = makeReception({of_b, of_a});

  // When: the round concludes
  auto [next_state, discarded] = phone_fact_reception_authority::conclude(state);

  // Then: both are reported as discarded, in order of receipt, and wait no longer
  EXPECT_EQ(discarded, (std::vector<DiscardedTransmission>{DiscardedTransmission{of_b}, DiscardedTransmission{of_a}}));
  EXPECT_TRUE(phone_fact_reception_authority::waiting(next_state).empty());
}

TEST(PhoneFactReceptionAuthority, HandsOverNothingAfterConclusion) {
  // Given: a transmission waited when the round concluded
  const OrderTransmitted fourth = makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21});
  auto [state, discarded] = phone_fact_reception_authority::conclude(makeReception({fourth}));

  // When: the orders for its step are taken
  auto [next_state, orders, late, superseded] = phone_fact_reception_authority::takeOrdersForStep(state, StepId{22});

  // Then: nothing is taken
  EXPECT_EQ(orders, std::vector<Order>{});
  EXPECT_TRUE(late.empty());
  EXPECT_TRUE(superseded.empty());
}

TEST(PhoneFactReceptionAuthority, DiscardsOrdersOnce) {
  // Given: a round concluded with a waiting transmission
  auto [state, first_discarded] =
      phone_fact_reception_authority::conclude(makeReception({makeTransmission(PLAYER_A, OrderNumber{4}, StepId{21})}));

  // When: it concludes again
  auto [next_state, discarded] = phone_fact_reception_authority::conclude(state);

  // Then: nothing is discarded again
  EXPECT_TRUE(discarded.empty());
}

}  // namespace platform
}  // namespace orbital
}  // namespace snake

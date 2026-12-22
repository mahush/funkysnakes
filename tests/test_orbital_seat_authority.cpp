#include <gtest/gtest.h>

#include <optional>
#include <tuple>
#include <utility>
#include <vector>

#include "domain/orbital/admission_policy.hpp"
#include "platform/orbital/seat_authority.hpp"

namespace snake {
namespace orbital {
namespace platform {

using admission_policy::GamePhase;
using seat_authority::JoinRejection;
using seat_authority::PhoneId;
using seat_authority::State;

namespace {

// Seats after a phone took a free seat before the first game
State takeSeat(State state, PhoneId phone, const PlayerId& seat) {
  return std::get<State>(seat_authority::join(std::move(state), GamePhase::NOT_STARTED, phone, seat));
}

// Seats with phone 1 on the seat of Player A and phone 2 on that of Player B
State makeTakenSeats() {
  return takeSeat(takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A), PhoneId{2}, PLAYER_B);
}

}  // namespace

/// @section seat_authority::initial

TEST(SeatAuthority, BeginsWithBothSeatsFree) {
  // When: the seats are set up
  const State state = seat_authority::initial();

  // Then: no seat is taken
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

/// @section seat_authority::join

TEST(SeatAuthority, LetsPhoneTakeFreeSeatBeforeGame) {
  // When: phone 1 joins the seat of Player B before the first game
  auto [state, rejection] =
      seat_authority::join(seat_authority::initial(), GamePhase::NOT_STARTED, PhoneId{1}, PLAYER_B);

  // Then: it took the seat
  EXPECT_EQ(rejection, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_A});
}

/// @brief A game runs only while its phase is RUNNING
TEST(SeatAuthority, LetsPhoneTakeFreeSeatOnceGameConcluded) {
  // When: phone 1 joins the seat of Player B once a game concluded
  auto [state, rejection] = seat_authority::join(seat_authority::initial(), GamePhase::CONCLUDED, PhoneId{1}, PLAYER_B);

  // Then: it took the seat
  EXPECT_EQ(rejection, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_A});
}

TEST(SeatAuthority, RejectsSeatTakenByAnotherPhone) {
  // Given: phone 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: phone 2 joins the same seat
  auto [state, rejection] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, PhoneId{2}, PLAYER_A);

  // Then: it is rejected, and the seat of Player B stays free
  EXPECT_EQ(rejection, JoinRejection::SEAT_TAKEN);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

TEST(SeatAuthority, RejectsJoinDuringGame) {
  // Given: phone 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: phone 2 joins the free seat of Player B while a game runs
  auto [state, rejection] = seat_authority::join(std::move(seated), GamePhase::RUNNING, PhoneId{2}, PLAYER_B);

  // Then: it is rejected, as a game runs, and the seat stays free
  EXPECT_EQ(rejection, JoinRejection::GAME_RUNNING);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

/// @brief During a game, the game running is the reason given, whatever else applies
TEST(SeatAuthority, NamesRunningGameBeforeAnyOtherReason) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: phone 1, seated already, joins a seat no player has while a game runs
  auto [state, rejection] = seat_authority::join(std::move(seated), GamePhase::RUNNING, PhoneId{1}, "Player C");

  // Then: it is rejected, as a game runs
  EXPECT_EQ(rejection, JoinRejection::GAME_RUNNING);
}

TEST(SeatAuthority, RejectsSeatOfPlayerWithoutOne) {
  // When: phone 1 joins the seat of a player the game has no seat for
  auto [state, rejection] =
      seat_authority::join(seat_authority::initial(), GamePhase::NOT_STARTED, PhoneId{1}, "Player C");

  // Then: it is rejected, and both seats stay free
  EXPECT_EQ(rejection, JoinRejection::NO_SUCH_SEAT);
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

TEST(SeatAuthority, RejectsSecondSeatForPhone) {
  // Given: phone 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: phone 1 joins the seat of Player B too
  auto [state, rejection] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, PhoneId{1}, PLAYER_B);

  // Then: it is rejected, and the seat of Player B stays free
  EXPECT_EQ(rejection, JoinRejection::PHONE_SEATED);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

/// @brief Its own seat is taken too, but by the phone itself, which is what the rejection names
TEST(SeatAuthority, RejectsPhoneJoiningItsOwnSeatAgain) {
  // Given: phone 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: phone 1 joins the seat of Player A again
  auto [state, rejection] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, PhoneId{1}, PLAYER_A);

  // Then: it is rejected as seated already
  EXPECT_EQ(rejection, JoinRejection::PHONE_SEATED);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

/// @brief Of the reasons that apply, the missing seat comes before the phone seated already
TEST(SeatAuthority, NamesMissingSeatBeforeSeatedPhone) {
  // Given: phone 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: phone 1 joins a seat no player has
  auto [state, rejection] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, PhoneId{1}, "Player C");

  // Then: it is rejected, as the game has no such seat
  EXPECT_EQ(rejection, JoinRejection::NO_SUCH_SEAT);
}

/// @brief Of the reasons that apply, the phone seated already comes before the seat taken by another one
TEST(SeatAuthority, NamesSeatedPhoneBeforeSeatTakenByAnother) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: phone 1, on the seat of Player A, joins the seat of Player B, which phone 2 took
  auto [state, rejection] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, PhoneId{1}, PLAYER_B);

  // Then: it is rejected as seated already
  EXPECT_EQ(rejection, JoinRejection::PHONE_SEATED);
}

/// @section seat_authority::leave

TEST(SeatAuthority, OpensSeatOfPhoneLeavingBeforeGame) {
  // Given: phone 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: phone 1 leaves before the first game
  const State state = seat_authority::leave(std::move(seated), GamePhase::NOT_STARTED, PhoneId{1});

  // Then: both seats are free
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

/// @brief A game runs only while its phase is RUNNING
TEST(SeatAuthority, OpensSeatOfPhoneLeavingOnceGameConcluded) {
  // Given: phone 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: phone 1 leaves once a game concluded
  const State state = seat_authority::leave(std::move(seated), GamePhase::CONCLUDED, PhoneId{1});

  // Then: both seats are free
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

TEST(SeatAuthority, LetsAnotherPhoneTakeSeatOpenedBeforeGame) {
  // Given: phone 1 took the seat of Player A and left
  State opened = seat_authority::leave(
      takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A), GamePhase::NOT_STARTED, PhoneId{1});

  // When: phone 2 joins that seat
  auto [state, rejection] = seat_authority::join(std::move(opened), GamePhase::NOT_STARTED, PhoneId{2}, PLAYER_A);

  // Then: it took the seat
  EXPECT_EQ(rejection, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

TEST(SeatAuthority, IgnoresPhoneWithoutSeatLeaving) {
  // Given: phone 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: phone 2, which never joined, leaves
  const State state = seat_authority::leave(std::move(seated), GamePhase::NOT_STARTED, PhoneId{2});

  // Then: phone 1 keeps its seat
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

/// @brief A phone that leaves again cannot open the seat a newer phone took after it
TEST(SeatAuthority, KeepsSeatOfNewerPhoneWhenEarlierOneLeavesAgain) {
  // Given: phone 1 took the seat of Player A and left, and phone 2 took that seat
  State opened = seat_authority::leave(
      takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A), GamePhase::NOT_STARTED, PhoneId{1});
  State retaken = takeSeat(std::move(opened), PhoneId{2}, PLAYER_A);

  // When: phone 1 leaves again
  const State state = seat_authority::leave(std::move(retaken), GamePhase::NOT_STARTED, PhoneId{1});

  // Then: phone 2 keeps the seat
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

TEST(SeatAuthority, KeepsSeatTakenWhenPhoneLeavesDuringGame) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: phone 1 leaves while a game runs
  const State state = seat_authority::leave(std::move(seated), GamePhase::RUNNING, PhoneId{1});

  // Then: its seat stays taken, so no phone takes its place
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{});
}

TEST(SeatAuthority, RejectsPhoneThatLeftDuringGameComingBackBeforeConclusion) {
  // Given: phone 1 left while a game runs
  State left = seat_authority::leave(makeTakenSeats(), GamePhase::RUNNING, PhoneId{1});

  // When: phone 1 joins its seat again while the game still runs
  auto [state, rejection] = seat_authority::join(std::move(left), GamePhase::RUNNING, PhoneId{1}, PLAYER_A);

  // Then: it is rejected, as a game runs, and both seats stay taken
  EXPECT_EQ(rejection, JoinRejection::GAME_RUNNING);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{});
}

TEST(SeatAuthority, KeepsBothSeatsTakenWhenBothPhonesLeaveDuringGame) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: both phones leave while a game runs
  const State state = seat_authority::leave(
      seat_authority::leave(std::move(seated), GamePhase::RUNNING, PhoneId{1}), GamePhase::RUNNING, PhoneId{2});

  // Then: both seats stay taken
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{});
}

/// @section seat_authority::observeConclusion

TEST(SeatAuthority, OpensBothSeatsAtConclusion) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: the game concludes
  const State state = seat_authority::observeConclusion(std::move(seated));

  // Then: both seats are free
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

TEST(SeatAuthority, LetsNewPhoneJoinAfterConclusion) {
  // Given: a game concluded
  State concluded = seat_authority::observeConclusion(makeTakenSeats());

  // When: phone 3, which did not play it, joins the seat of Player A
  auto [state, rejection] = seat_authority::join(std::move(concluded), GamePhase::CONCLUDED, PhoneId{3}, PLAYER_A);

  // Then: it took the seat
  EXPECT_EQ(rejection, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

TEST(SeatAuthority, LetsPhoneThatLeftDuringGameJoinNextOne) {
  // Given: phone 1 left during a game, which then concluded
  State concluded =
      seat_authority::observeConclusion(seat_authority::leave(makeTakenSeats(), GamePhase::RUNNING, PhoneId{1}));

  // When: phone 1 joins the seat of Player B
  auto [state, rejection] = seat_authority::join(std::move(concluded), GamePhase::CONCLUDED, PhoneId{1}, PLAYER_B);

  // Then: it took the seat
  EXPECT_EQ(rejection, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_A});
}

/// @brief It keeps no phase of its own, so it relies on one conclusion per host composition
TEST(SeatAuthority, OpensSeatsTakenSinceEarlierConclusionWhenOneIsObservedAgain) {
  // Given: a game concluded, and phone 3 took the seat of Player A
  State concluded = seat_authority::observeConclusion(makeTakenSeats());
  State retaken =
      std::get<State>(seat_authority::join(std::move(concluded), GamePhase::CONCLUDED, PhoneId{3}, PLAYER_A));

  // When: a conclusion is observed again
  const State state = seat_authority::observeConclusion(std::move(retaken));

  // Then: the seat of phone 3 is free too
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

/// @section seat_authority::startPossible

TEST(SeatAuthority, AllowsStartWithBothSeatsTaken) {
  // Given: both seats are taken
  const State seated = makeTakenSeats();

  // When: whether a start may go ahead is asked
  const bool possible = seat_authority::startPossible(seated);

  // Then: it may
  EXPECT_TRUE(possible);
}

TEST(SeatAuthority, AllowsNoStartWhileSeatIsFree) {
  // Given: phone 1 took the seat of Player A
  const State seated = takeSeat(seat_authority::initial(), PhoneId{1}, PLAYER_A);

  // When: whether a start may go ahead is asked
  const bool possible = seat_authority::startPossible(seated);

  // Then: it may not
  EXPECT_FALSE(possible);
}

}  // namespace platform
}  // namespace orbital
}  // namespace snake

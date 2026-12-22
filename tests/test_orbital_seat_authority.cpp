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
using seat_authority::JoinRefusal;
using seat_authority::ParticipantId;
using seat_authority::State;

namespace {

// Seats after a participant took a free seat before the first game
State takeSeat(State state, ParticipantId participant, const PlayerId& seat) {
  return std::get<State>(seat_authority::join(std::move(state), GamePhase::NOT_STARTED, participant, seat));
}

// Seats with participant 1 on the seat of Player A and participant 2 on that of Player B
State makeTakenSeats() {
  return takeSeat(takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A), ParticipantId{2}, PLAYER_B);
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

TEST(SeatAuthority, LetsParticipantTakeFreeSeatBeforeGame) {
  // When: participant 1 joins the seat of Player B before the first game
  auto [state, refusal] =
      seat_authority::join(seat_authority::initial(), GamePhase::NOT_STARTED, ParticipantId{1}, PLAYER_B);

  // Then: it took the seat
  EXPECT_EQ(refusal, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_A});
}

/// @brief A game runs only while its phase is RUNNING
TEST(SeatAuthority, LetsParticipantTakeFreeSeatOnceGameConcluded) {
  // When: participant 1 joins the seat of Player B once a game concluded
  auto [state, refusal] =
      seat_authority::join(seat_authority::initial(), GamePhase::CONCLUDED, ParticipantId{1}, PLAYER_B);

  // Then: it took the seat
  EXPECT_EQ(refusal, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_A});
}

TEST(SeatAuthority, RefusesSeatTakenByAnotherParticipant) {
  // Given: participant 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: participant 2 joins the same seat
  auto [state, refusal] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, ParticipantId{2}, PLAYER_A);

  // Then: it is refused, and the seat of Player B stays free
  EXPECT_EQ(refusal, JoinRefusal::SEAT_TAKEN);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

TEST(SeatAuthority, RefusesJoinDuringGame) {
  // Given: participant 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: participant 2 joins the free seat of Player B while a game runs
  auto [state, refusal] = seat_authority::join(std::move(seated), GamePhase::RUNNING, ParticipantId{2}, PLAYER_B);

  // Then: it is refused, as a game runs, and the seat stays free
  EXPECT_EQ(refusal, JoinRefusal::GAME_RUNNING);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

/// @brief During a game, the game running is the reason given, whatever else applies
TEST(SeatAuthority, NamesRunningGameBeforeAnyOtherReason) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: participant 1, seated already, joins a seat no player has while a game runs
  auto [state, refusal] = seat_authority::join(std::move(seated), GamePhase::RUNNING, ParticipantId{1}, "Player C");

  // Then: it is refused, as a game runs
  EXPECT_EQ(refusal, JoinRefusal::GAME_RUNNING);
}

TEST(SeatAuthority, RefusesSeatOfPlayerWithoutOne) {
  // When: participant 1 joins the seat of a player the game has no seat for
  auto [state, refusal] =
      seat_authority::join(seat_authority::initial(), GamePhase::NOT_STARTED, ParticipantId{1}, "Player C");

  // Then: it is refused, and both seats stay free
  EXPECT_EQ(refusal, JoinRefusal::NO_SUCH_SEAT);
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

TEST(SeatAuthority, RefusesSecondSeatForParticipant) {
  // Given: participant 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: participant 1 joins the seat of Player B too
  auto [state, refusal] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, ParticipantId{1}, PLAYER_B);

  // Then: it is refused, and the seat of Player B stays free
  EXPECT_EQ(refusal, JoinRefusal::PARTICIPANT_SEATED);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

/// @brief Its own seat is taken too, but by the participant itself, which is what the refusal names
TEST(SeatAuthority, RefusesParticipantJoiningItsOwnSeatAgain) {
  // Given: participant 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: participant 1 joins the seat of Player A again
  auto [state, refusal] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, ParticipantId{1}, PLAYER_A);

  // Then: it is refused as seated already
  EXPECT_EQ(refusal, JoinRefusal::PARTICIPANT_SEATED);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

/// @brief Of the reasons that apply, the missing seat comes before the participant seated already
TEST(SeatAuthority, NamesMissingSeatBeforeSeatedParticipant) {
  // Given: participant 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: participant 1 joins a seat no player has
  auto [state, refusal] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, ParticipantId{1}, "Player C");

  // Then: it is refused, as the game has no such seat
  EXPECT_EQ(refusal, JoinRefusal::NO_SUCH_SEAT);
}

/// @brief Of the reasons that apply, the participant seated already comes before the seat taken by another one
TEST(SeatAuthority, NamesSeatedParticipantBeforeSeatTakenByAnother) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: participant 1, on the seat of Player A, joins the seat of Player B, which participant 2 took
  auto [state, refusal] = seat_authority::join(std::move(seated), GamePhase::NOT_STARTED, ParticipantId{1}, PLAYER_B);

  // Then: it is refused as seated already
  EXPECT_EQ(refusal, JoinRefusal::PARTICIPANT_SEATED);
}

/// @section seat_authority::leave

TEST(SeatAuthority, OpensSeatOfParticipantLeavingBeforeGame) {
  // Given: participant 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: participant 1 leaves before the first game
  const State state = seat_authority::leave(std::move(seated), GamePhase::NOT_STARTED, ParticipantId{1});

  // Then: both seats are free
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

/// @brief A game runs only while its phase is RUNNING
TEST(SeatAuthority, OpensSeatOfParticipantLeavingOnceGameConcluded) {
  // Given: participant 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: participant 1 leaves once a game concluded
  const State state = seat_authority::leave(std::move(seated), GamePhase::CONCLUDED, ParticipantId{1});

  // Then: both seats are free
  EXPECT_EQ(seat_authority::freeSeats(state), (std::vector<PlayerId>{PLAYER_A, PLAYER_B}));
}

TEST(SeatAuthority, LetsAnotherParticipantTakeSeatOpenedBeforeGame) {
  // Given: participant 1 took the seat of Player A and left
  State opened = seat_authority::leave(
      takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A), GamePhase::NOT_STARTED, ParticipantId{1});

  // When: participant 2 joins that seat
  auto [state, refusal] = seat_authority::join(std::move(opened), GamePhase::NOT_STARTED, ParticipantId{2}, PLAYER_A);

  // Then: it took the seat
  EXPECT_EQ(refusal, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

TEST(SeatAuthority, IgnoresParticipantWithoutSeatLeaving) {
  // Given: participant 1 took the seat of Player A
  State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: participant 2, which never joined, leaves
  const State state = seat_authority::leave(std::move(seated), GamePhase::NOT_STARTED, ParticipantId{2});

  // Then: participant 1 keeps its seat
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

/// @brief A participant that leaves again cannot open the seat a newer participant took after it
TEST(SeatAuthority, KeepsSeatOfNewerParticipantWhenEarlierOneLeavesAgain) {
  // Given: participant 1 took the seat of Player A and left, and participant 2 took that seat
  State opened = seat_authority::leave(
      takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A), GamePhase::NOT_STARTED, ParticipantId{1});
  State retaken = takeSeat(std::move(opened), ParticipantId{2}, PLAYER_A);

  // When: participant 1 leaves again
  const State state = seat_authority::leave(std::move(retaken), GamePhase::NOT_STARTED, ParticipantId{1});

  // Then: participant 2 keeps the seat
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

TEST(SeatAuthority, KeepsSeatTakenWhenParticipantLeavesDuringGame) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: participant 1 leaves while a game runs
  const State state = seat_authority::leave(std::move(seated), GamePhase::RUNNING, ParticipantId{1});

  // Then: its seat stays taken, so no participant takes its place
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{});
}

TEST(SeatAuthority, RefusesParticipantThatLeftDuringGameComingBackBeforeConclusion) {
  // Given: participant 1 left while a game runs
  State left = seat_authority::leave(makeTakenSeats(), GamePhase::RUNNING, ParticipantId{1});

  // When: participant 1 joins its seat again while the game still runs
  auto [state, refusal] = seat_authority::join(std::move(left), GamePhase::RUNNING, ParticipantId{1}, PLAYER_A);

  // Then: it is refused, as a game runs, and both seats stay taken
  EXPECT_EQ(refusal, JoinRefusal::GAME_RUNNING);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{});
}

TEST(SeatAuthority, KeepsBothSeatsTakenWhenBothParticipantsLeaveDuringGame) {
  // Given: both seats are taken
  State seated = makeTakenSeats();

  // When: both participants leave while a game runs
  const State state =
      seat_authority::leave(seat_authority::leave(std::move(seated), GamePhase::RUNNING, ParticipantId{1}),
                            GamePhase::RUNNING,
                            ParticipantId{2});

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

TEST(SeatAuthority, LetsNewParticipantJoinAfterConclusion) {
  // Given: a game concluded
  State concluded = seat_authority::observeConclusion(makeTakenSeats());

  // When: participant 3, which did not play it, joins the seat of Player A
  auto [state, refusal] = seat_authority::join(std::move(concluded), GamePhase::CONCLUDED, ParticipantId{3}, PLAYER_A);

  // Then: it took the seat
  EXPECT_EQ(refusal, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_B});
}

TEST(SeatAuthority, LetsParticipantThatLeftDuringGameJoinNextOne) {
  // Given: participant 1 left during a game, which then concluded
  State concluded =
      seat_authority::observeConclusion(seat_authority::leave(makeTakenSeats(), GamePhase::RUNNING, ParticipantId{1}));

  // When: participant 1 joins the seat of Player B
  auto [state, refusal] = seat_authority::join(std::move(concluded), GamePhase::CONCLUDED, ParticipantId{1}, PLAYER_B);

  // Then: it took the seat
  EXPECT_EQ(refusal, std::nullopt);
  EXPECT_EQ(seat_authority::freeSeats(state), std::vector<PlayerId>{PLAYER_A});
}

/// @brief It keeps no phase of its own, so it relies on one conclusion per host composition
TEST(SeatAuthority, OpensSeatsTakenSinceEarlierConclusionWhenOneIsObservedAgain) {
  // Given: a game concluded, and participant 3 took the seat of Player A
  State concluded = seat_authority::observeConclusion(makeTakenSeats());
  State retaken =
      std::get<State>(seat_authority::join(std::move(concluded), GamePhase::CONCLUDED, ParticipantId{3}, PLAYER_A));

  // When: a conclusion is observed again
  const State state = seat_authority::observeConclusion(std::move(retaken));

  // Then: the seat of participant 3 is free too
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
  // Given: participant 1 took the seat of Player A
  const State seated = takeSeat(seat_authority::initial(), ParticipantId{1}, PLAYER_A);

  // When: whether a start may go ahead is asked
  const bool possible = seat_authority::startPossible(seated);

  // Then: it may not
  EXPECT_FALSE(possible);
}

}  // namespace platform
}  // namespace orbital
}  // namespace snake

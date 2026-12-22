#pragma once

#include <map>
#include <optional>
#include <tuple>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/admission_policy.hpp"

namespace snake {
namespace orbital {
namespace platform {
namespace seat_authority {

/**
 * Seat Authority - owns who may join a game on the host, and when a start may go ahead
 *
 * Platform Authority: a game has two seats, one for Player A and one for Player B. A participant joins a seat for one
 * game. A participant may join only while no game runs, and only on a free seat; otherwise it is refused, with the
 * reason. While no game runs, a seat opens when its participant leaves. During a game no seat opens: a participant that
 * leaves cannot come back before the next game, and no other participant takes its place. At the conclusion both seats
 * open, so any participant may join the next game. A start may go ahead once both seats are taken.
 *
 * Whether a game runs is the domain's fact (Round Authority): it is given as the game's phase with each join and leave,
 * and a game runs while the phase is RUNNING. The Authority keeps no phase of its own. A start once a game has started,
 * also after its conclusion, is the Admission Policy's to refuse. It decides nothing within a game (Domain
 * Application).
 *
 * @esa role Platform Authority
 */

/**
 * @brief Identifies one participant, also across games
 *
 * There is one participant per phone, and a new phone is a new participant; no participant spans two phones.
 */
struct ParticipantId {
  int value;

  bool operator==(const ParticipantId& other) const noexcept { return value == other.value; }
  bool operator!=(const ParticipantId& other) const noexcept { return value != other.value; }
};

/**
 * @brief Why a participant may not join; of several that apply, the first one listed here
 */
enum class JoinRefusal {
  GAME_RUNNING,        // A game runs
  NO_SUCH_SEAT,        // The game has no seat for this player
  PARTICIPANT_SEATED,  // The participant took a seat already, this one or the other
  SEAT_TAKEN           // Another participant took the seat
};

/**
 * @brief Seat state owned by the Seat Authority
 *
 * A value that callers store, pass and replace with the results of the transitions below. Its fields are private: it
 * is read through the queries and evolves only through the transitions.
 */
class State {
 private:
  State() = default;

  std::map<PlayerId, std::optional<ParticipantId>> seats_;  // Every seat, with the participant that took it

  // Construction
  friend State initial();

  // Transitions
  friend std::tuple<State, std::optional<JoinRefusal>> join(State state,
                                                            admission_policy::GamePhase phase,
                                                            ParticipantId participant,
                                                            const PlayerId& seat);
  friend State leave(State state, admission_policy::GamePhase phase, ParticipantId participant);
  friend State observeConclusion(State state);

  // Queries
  friend std::vector<PlayerId> freeSeats(const State& state);
  friend bool startPossible(const State& state);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

/**
 * @brief Set up the seats before the first game
 *
 * @return State with the seats of Player A and Player B free
 */
State initial();

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

/**
 * @brief Let a participant join a seat
 *
 * While no game runs, the participant takes the seat if it is free. Otherwise the participant is refused, and nothing
 * changes.
 *
 * Admitted input: any phase; any participant and any player, also a participant that took a seat already and a player
 * without a seat.
 *
 * @param state Current seat state
 * @param phase Phase of the game when the participant joins
 * @param participant The participant that joins
 * @param seat The player whose seat the participant joins
 * @return Tuple of (updated state, why the participant may not join, empty if it took the seat)
 */
std::tuple<State, std::optional<JoinRefusal>> join(State state,
                                                   admission_policy::GamePhase phase,
                                                   ParticipantId participant,
                                                   const PlayerId& seat);

/**
 * @brief A participant leaves
 *
 * While no game runs, the seat the participant took opens. During a game, the seat stays taken until the conclusion. A
 * participant without a seat changes nothing.
 *
 * Admitted input: any phase; any participant, also one that never joined or left already.
 *
 * @param state Current seat state
 * @param phase Phase of the game when the participant leaves
 * @param participant The participant that left
 * @return Updated seat state
 */
State leave(State state, admission_policy::GamePhase phase, ParticipantId participant);

/**
 * @brief Observe the game's conclusion
 *
 * Both seats open. The Authority keeps no phase of its own, so it opens them whenever a conclusion is observed, also
 * the seats taken since an earlier one.
 *
 * Admitted input: one conclusion per host composition, as each plays one game.
 *
 * @param state Current seat state
 * @return Updated seat state
 */
State observeConclusion(State state);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

/**
 * @brief The seats no participant took
 *
 * @param state Current seat state
 * @return Players whose seats are free, Player A before Player B
 */
std::vector<PlayerId> freeSeats(const State& state);

/**
 * @brief Whether the seats let a start go ahead, as both are taken
 *
 * It answers for the seats only, in every phase; whether the game's phase admits a start is the Admission Policy's.
 *
 * @param state Current seat state
 * @return True once no seat is free
 */
bool startPossible(const State& state);

}  // namespace seat_authority
}  // namespace platform
}  // namespace orbital
}  // namespace snake

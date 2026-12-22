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
 * Seat Authority - owns which phone may join a game on the host, and whether the seats let a start go ahead
 *
 * It does not decide whether a game runs (Round Authority) or whether the game's phase admits a start (Admission
 * Policy).
 *
 * @esa role Platform Authority
 */

/**
 * No two phones share an id.
 */
struct PhoneId {
  int value;

  bool operator==(const PhoneId& other) const noexcept { return value == other.value; }
  bool operator!=(const PhoneId& other) const noexcept { return value != other.value; }
};

enum class JoinRejection {
  GAME_RUNNING,
  NO_SUCH_SEAT,
  PHONE_SEATED,
  SEAT_TAKEN,
};

class State {
 private:
  State() = default;

  std::map<PlayerId, std::optional<PhoneId>> seats_;

  friend State initial();

  friend std::tuple<State, std::optional<JoinRejection>> join(State state,
                                                              admission_policy::GamePhase phase,
                                                              PhoneId phone,
                                                              const PlayerId& seat);
  friend State leave(State state, admission_policy::GamePhase phase, PhoneId phone);
  friend State observeConclusion(State state);

  friend std::vector<PlayerId> freeSeats(const State& state);
  friend bool startPossible(const State& state);
};

// ============================================================================
// Construction: establish a valid initial state from explicit setup
// ============================================================================

State initial();

// ============================================================================
// Transitions: evolve the state; return it with outputs it does not encode itself
// ============================================================================

std::tuple<State, std::optional<JoinRejection>> join(State state,
                                                     admission_policy::GamePhase phase,
                                                     PhoneId phone,
                                                     const PlayerId& seat);

State leave(State state, admission_policy::GamePhase phase, PhoneId phone);

/**
 * Admitted input: one conclusion per host composition.
 */
State observeConclusion(State state);

// ============================================================================
// Queries: read the state without evolving it
// ============================================================================

std::vector<PlayerId> freeSeats(const State& state);

bool startPossible(const State& state);

}  // namespace seat_authority
}  // namespace platform
}  // namespace orbital
}  // namespace snake

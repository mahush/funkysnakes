#include "platform/orbital/seat_authority.hpp"

#include <optional>
#include <tuple>
#include <utility>

#include "domain/common/players.hpp"
#include "domain/orbital/admission_policy.hpp"
#include "snake/container_utils.hpp"

namespace snake {
namespace orbital {
namespace platform {
namespace seat_authority {

using admission_policy::GamePhase;

State initial() {
  State state;
  state.seats_ = {{PLAYER_A, std::nullopt}, {PLAYER_B, std::nullopt}};
  return state;
}

std::tuple<State, std::optional<JoinRefusal>> join(State state,
                                                   GamePhase phase,
                                                   ParticipantId participant,
                                                   const PlayerId& seat) {
  if (phase == GamePhase::RUNNING) {
    return {std::move(state), JoinRefusal::GAME_RUNNING};
  }
  const std::optional<std::optional<ParticipantId>> seat_holder = containers::valueAt(state.seats_, seat);
  if (!seat_holder) {
    return {std::move(state), JoinRefusal::NO_SUCH_SEAT};
  }
  if (containers::keyOf(state.seats_, std::optional<ParticipantId>{participant})) {
    return {std::move(state), JoinRefusal::PARTICIPANT_SEATED};
  }
  if (*seat_holder) {
    return {std::move(state), JoinRefusal::SEAT_TAKEN};
  }
  state.seats_[seat] = participant;
  return {std::move(state), std::nullopt};
}

State leave(State state, GamePhase phase, ParticipantId participant) {
  // During a game no seat opens
  if (phase == GamePhase::RUNNING) {
    return state;
  }
  if (const std::optional<PlayerId> seat = containers::keyOf(state.seats_, std::optional<ParticipantId>{participant})) {
    state.seats_[*seat] = std::nullopt;
  }
  return state;
}

State observeConclusion(State state) {
  for (auto& [seat, participant] : state.seats_) {
    participant = std::nullopt;
  }
  return state;
}

std::vector<PlayerId> freeSeats(const State& state) {
  return containers::keysWhere(state.seats_,
                               [](const std::optional<ParticipantId>& participant) { return !participant; });
}

bool startPossible(const State& state) { return freeSeats(state).empty(); }

}  // namespace seat_authority
}  // namespace platform
}  // namespace orbital
}  // namespace snake

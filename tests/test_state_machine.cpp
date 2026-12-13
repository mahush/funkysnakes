// Tests for the state machine: each pins a guarantee stated in snake/state_machine.hpp.

#include <gtest/gtest.h>

#include <type_traits>
#include <variant>

#include "snake/state_machine.hpp"

namespace {

namespace fsm = snake::fsm;

// A turnstile: it unlocks once enough coins are paid and locks again after a passage

struct Locked {
  bool operator==(const Locked& /*other*/) const noexcept { return true; }
};
struct Unlocked {
  int paid;

  bool operator==(const Unlocked& other) const noexcept { return paid == other.paid; }
};
using TurnstileState = std::variant<Locked, Unlocked>;

struct Coin {
  int amount;
};
struct Push {};
using TurnstileEvent = std::variant<Coin, Push>;

struct Counts {
  int coins;
  int passages;

  bool operator==(const Counts& other) const noexcept { return coins == other.coins && passages == other.passages; }
};

constexpr int FARE = 2;

fsm::DataAndOneOf<Counts, Unlocked, Locked> pay(Counts counts, const Locked& /*current_state*/, const Coin& coin) {
  counts.coins += coin.amount;
  if (coin.amount < FARE) {
    return {counts, Locked{}};
  }
  return {counts, Unlocked{coin.amount}};
}

fsm::DataAndOneOf<Counts, Unlocked> payMore(Counts counts, const Unlocked& current_state, const Coin& coin) {
  counts.coins += coin.amount;
  return {counts, Unlocked{current_state.paid + coin.amount}};
}

fsm::DataAndOneOf<Counts, Locked> stayLocked(Counts counts, const Locked& current_state, const Push& /*push*/) {
  return {counts, current_state};
}

fsm::DataAndOneOf<Counts, Locked> pass(Counts counts, const Unlocked& /*current_state*/, const Push& /*push*/) {
  ++counts.passages;
  return {counts, Locked{}};
}

using Turnstile = fsm::StateMachine<Counts,
                                    TurnstileState,
                                    TurnstileEvent,
                                    fsm::Transition<Locked, Coin, pay>,
                                    fsm::Transition<Unlocked, Coin, payMore>,
                                    fsm::Transition<Locked, Push, stayLocked>,
                                    fsm::Transition<Unlocked, Push, pass>>;
using CountedTurnstile = fsm::ExtendedState<Counts, TurnstileState>;

}  // namespace

/// @section StateMachine::process

TEST(StateMachine, MovesByTransitionOfCurrentStateAndEvent) {
  // When: an unlocked turnstile is pushed
  const auto [counts, state] = Turnstile::process(CountedTurnstile{Counts{2, 0}, Unlocked{2}}, Push{});

  // Then: the passage locks it and is counted
  EXPECT_EQ(state, TurnstileState{Locked{}});
  EXPECT_EQ(counts, (Counts{2, 1}));
}

TEST(StateMachine, MovesToStateTheTransitionChooses) {
  // When: the fare is paid at a locked turnstile
  const auto [counts, state] = Turnstile::process(CountedTurnstile{Counts{0, 0}, Locked{}}, Coin{2});

  // Then: it unlocks
  EXPECT_EQ(state, TurnstileState{Unlocked{2}});
  EXPECT_EQ(counts, (Counts{2, 0}));
}

/// @brief Staying in a state does not leave the data unchanged
TEST(StateMachine, ReturnsDataOfTransitionThatKeepsState) {
  // When: less than the fare is paid at a locked turnstile
  const auto [counts, state] = Turnstile::process(CountedTurnstile{Counts{0, 0}, Locked{}}, Coin{1});

  // Then: it stays locked and counts the coin
  EXPECT_EQ(state, TurnstileState{Locked{}});
  EXPECT_EQ(counts, (Counts{1, 0}));
}

TEST(StateMachine, PassesDataOfCurrentStateToTransition) {
  // When: more is paid at an unlocked turnstile
  const auto [counts, state] = Turnstile::process(CountedTurnstile{Counts{3, 0}, Unlocked{3}}, Coin{1});

  // Then: the payment adds to what the unlocked state carries
  EXPECT_EQ(state, TurnstileState{Unlocked{4}});
  EXPECT_EQ(counts, (Counts{4, 0}));
}

TEST(StateMachine, KeepsDataTransitionReturnsUnchanged) {
  // When: a locked turnstile is pushed
  const auto [counts, state] = Turnstile::process(CountedTurnstile{Counts{5, 2}, Locked{}}, Push{});

  // Then: nothing changes
  EXPECT_EQ(state, TurnstileState{Locked{}});
  EXPECT_EQ(counts, (Counts{5, 2}));
}

/// @section DataAndOneOf

/// @brief A transition can move only to a state its signature declares
TEST(StateMachine, DataAndOneOfIsMadeOnlyFromDeclaredStates) {
  // When: the ways a result moving to Locked only can be made are checked
  const bool from_declared = std::is_constructible_v<fsm::DataAndOneOf<Counts, Locked>, Counts, Locked>;
  const bool from_undeclared = std::is_constructible_v<fsm::DataAndOneOf<Counts, Locked>, Counts, Unlocked>;
  const bool from_any_state = std::is_constructible_v<fsm::DataAndOneOf<Counts, Locked>, Counts, TurnstileState>;

  // Then: only the declared state makes one
  EXPECT_TRUE(from_declared);
  EXPECT_FALSE(from_undeclared);
  EXPECT_FALSE(from_any_state);
}

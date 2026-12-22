// Tests for the Orbital Handover Flashes: which granted handovers the Orbital Orders terminal lights up, and until
// when.

#include <gtest/gtest.h>

#include <chrono>

#include "snake/orbital_handover_flashes.hpp"

namespace snake {

namespace {

using orbital::OrderNumber;
using orbital::game_boundary::StepReport;
using orbital::round_authority::HandoverGranted;
using orbital_handover_flashes::Clock;
using orbital_handover_flashes::FLASH_DURATION;
using orbital_handover_flashes::FlashingBonuses;
using orbital_handover_flashes::GrantedBonuses;
using orbital_handover_flashes::HandoverFlashes;

// The time the given span after the clock's epoch
Clock::time_point makeTime(std::chrono::milliseconds since_start) { return Clock::time_point{} + since_start; }

}  // namespace

/// @section orbital_handover_flashes::collectGranted

TEST(OrbitalHandoverFlashes, CollectsBonusOfEachGrantedHandover) {
  // Given: a step report that grants a handover to each player
  StepReport step;
  step.handovers = {HandoverGranted{PLAYER_A, OrderNumber{2}, 1, 10}, HandoverGranted{PLAYER_B, OrderNumber{3}, 2, 20}};

  // When: its handovers are collected
  const GrantedBonuses granted = orbital_handover_flashes::collectGranted({}, step);

  // Then: each player's bonus results
  EXPECT_EQ(granted, (GrantedBonuses{{PLAYER_A, 10}, {PLAYER_B, 20}}));
}

/// @brief A player's latest handover is the one that lights up
TEST(OrbitalHandoverFlashes, ReplacesCollectedBonusOfPlayerGrantedAgain) {
  // Given: a step report that grants Player A another handover
  StepReport step;
  step.handovers = {HandoverGranted{PLAYER_A, OrderNumber{4}, 2, 20}};

  // When: it is collected after an earlier handover of each player
  const GrantedBonuses granted = orbital_handover_flashes::collectGranted({{PLAYER_A, 10}, {PLAYER_B, 15}}, step);

  // Then: Player A's bonus is the later one, Player B's stays
  EXPECT_EQ(granted, (GrantedBonuses{{PLAYER_A, 20}, {PLAYER_B, 15}}));
}

/// @section orbital_handover_flashes::lightUp

TEST(OrbitalHandoverFlashes, LightsUpGrantedHandoverForFlashDuration) {
  // When: a granted handover lights up
  const HandoverFlashes flashes =
      orbital_handover_flashes::lightUp({}, {{PLAYER_A, 10}}, makeTime(std::chrono::milliseconds{100}));

  // Then: it lights up with its bonus until the flash duration passed
  ASSERT_EQ(flashes.size(), 1U);
  EXPECT_EQ(flashes.at(PLAYER_A).bonus, 10);
  EXPECT_EQ(flashes.at(PLAYER_A).until, makeTime(std::chrono::milliseconds{100}) + FLASH_DURATION);
}

TEST(OrbitalHandoverFlashes, KeepsFlashOfPlayerGrantedNothing) {
  // Given: Player A's handover lights up
  const HandoverFlashes lit =
      orbital_handover_flashes::lightUp({}, {{PLAYER_A, 10}}, makeTime(std::chrono::milliseconds{0}));

  // When: Player B's handover lights up later
  const HandoverFlashes flashes =
      orbital_handover_flashes::lightUp(lit, {{PLAYER_B, 20}}, makeTime(std::chrono::milliseconds{300}));

  // Then: Player A's flash stays as it was
  EXPECT_EQ(flashes.at(PLAYER_A).bonus, 10);
  EXPECT_EQ(flashes.at(PLAYER_A).until, makeTime(std::chrono::milliseconds{0}) + FLASH_DURATION);
}

/// @section orbital_handover_flashes::dropGoneOut

/// @brief A flash goes out once its time is up, not a moment later
TEST(OrbitalHandoverFlashes, DropsFlashOnceFlashDurationPassed) {
  // Given: a handover lit up at time 0
  const HandoverFlashes lit =
      orbital_handover_flashes::lightUp({}, {{PLAYER_A, 10}}, makeTime(std::chrono::milliseconds{0}));

  // When: the flash duration passed
  const HandoverFlashes flashes = orbital_handover_flashes::dropGoneOut(lit, makeTime(FLASH_DURATION));

  // Then: it no longer lights up
  EXPECT_TRUE(flashes.empty());
}

TEST(OrbitalHandoverFlashes, KeepsFlashWithinFlashDuration) {
  // Given: a handover lit up at time 0
  const HandoverFlashes lit =
      orbital_handover_flashes::lightUp({}, {{PLAYER_A, 10}}, makeTime(std::chrono::milliseconds{0}));

  // When: less than the flash duration passed
  const HandoverFlashes flashes =
      orbital_handover_flashes::dropGoneOut(lit, makeTime(FLASH_DURATION - std::chrono::milliseconds{1}));

  // Then: it still lights up
  EXPECT_EQ(flashes.size(), 1U);
}

/// @section orbital_handover_flashes::bonusesOf

TEST(OrbitalHandoverFlashes, GivesBonusOfEachFlash) {
  // Given: a handover of each player lit up
  const HandoverFlashes flashes =
      orbital_handover_flashes::lightUp({}, {{PLAYER_A, 10}, {PLAYER_B, 20}}, makeTime(std::chrono::milliseconds{0}));

  // When: their bonuses are read
  const FlashingBonuses bonuses = orbital_handover_flashes::bonusesOf(flashes);

  // Then: each player's bonus results
  EXPECT_EQ(bonuses, (FlashingBonuses{{PLAYER_A, 10}, {PLAYER_B, 20}}));
}

}  // namespace snake

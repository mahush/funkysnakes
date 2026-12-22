#pragma once

#include <chrono>
#include <map>

#include "domain/common/players.hpp"
#include "domain/orbital/game_boundary.hpp"

namespace snake {
namespace orbital_handover_flashes {

/**
 * Orbital Handover Flashes - which granted handovers the Orbital Orders terminal lights up, and until when
 *
 * Imperative-shell helper without game meaning: a handover the shared screen's step reports grant lights up in its
 * player's panel for a while, with its bonus; a later handover of the same player replaces it.
 */

using Clock = std::chrono::steady_clock;

// How long a granted handover lights up
constexpr std::chrono::milliseconds FLASH_DURATION{800};

/**
 * @brief Bonus per player of the handovers granted, the latest one per player
 */
using GrantedBonuses = std::map<PlayerId, int>;

/**
 * @brief Bonus per player of the handovers that light up
 */
using FlashingBonuses = std::map<PlayerId, int>;

/**
 * @brief A granted handover that lights up: its bonus, and when it goes out
 */
struct HandoverFlash {
  int bonus{0};
  Clock::time_point until;
};

/**
 * @brief The handover that lights up, per player
 */
using HandoverFlashes = std::map<PlayerId, HandoverFlash>;

/**
 * @brief Add the handovers a step report grants
 *
 * @param granted Handovers granted so far
 * @param step Step report whose handovers are collected
 * @return The handovers granted so far, each player's replaced by the step's, if it grants one to them
 */
GrantedBonuses collectGranted(GrantedBonuses granted, const orbital::game_boundary::StepReport& step);

/**
 * @brief Light up granted handovers for FLASH_DURATION from now
 *
 * @param flashes Handovers that light up
 * @param granted Handovers granted since the flashes were last lit up
 * @param now Current time
 * @return The flashes, each player's replaced by their granted handover, if they have one
 */
HandoverFlashes lightUp(HandoverFlashes flashes, const GrantedBonuses& granted, Clock::time_point now);

/**
 * @brief Drop the flashes that went out
 *
 * @param flashes Handovers that light up
 * @param now Current time
 * @return The flashes that still light up after now
 */
HandoverFlashes dropGoneOut(HandoverFlashes flashes, Clock::time_point now);

/**
 * @brief Bonus per player of the flashes
 */
FlashingBonuses bonusesOf(const HandoverFlashes& flashes);

}  // namespace orbital_handover_flashes
}  // namespace snake

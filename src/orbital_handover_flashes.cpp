#include "snake/orbital_handover_flashes.hpp"

#include <iterator>

namespace snake {
namespace orbital_handover_flashes {

GrantedBonuses collectGranted(GrantedBonuses granted, const orbital::game_boundary::StepReport& step) {
  for (const orbital::round_authority::HandoverGranted& handover : step.handovers) {
    granted[handover.player] = handover.bonus;
  }
  return granted;
}

HandoverFlashes lightUp(HandoverFlashes flashes, const GrantedBonuses& granted, Clock::time_point now) {
  for (const auto& [player, bonus] : granted) {
    flashes[player] = HandoverFlash{bonus, now + FLASH_DURATION};
  }
  return flashes;
}

HandoverFlashes dropGoneOut(HandoverFlashes flashes, Clock::time_point now) {
  for (auto it = flashes.begin(); it != flashes.end();) {
    it = it->second.until <= now ? flashes.erase(it) : std::next(it);
  }
  return flashes;
}

FlashingBonuses bonusesOf(const HandoverFlashes& flashes) {
  FlashingBonuses bonuses;
  for (const auto& [player, flash] : flashes) {
    bonuses[player] = flash.bonus;
  }
  return bonuses;
}

}  // namespace orbital_handover_flashes
}  // namespace snake

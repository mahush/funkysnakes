#pragma once

#include "domain/orbital/arena_authority.hpp"
#include "domain/orbital/orbital_game_domain_application.hpp"

namespace snake {
namespace orbital {
namespace orbital_game_domain_application {

/**
 * Test setup seam of the Domain Application, part of neither of its interfaces: starts the game in a hand-picked world
 *
 * Only for tests and reference traces. A history that starts here cannot be replayed against a realization, which
 * always starts with the Board Setup Policy's start layout.
 */
struct TestAccess {
  static void startWithSetup(DomainApplication& game,
                             const PlayerId& player,
                             const arena_authority::RoundSetup& setup) {
    game.requireSideOf(player);
    game.requireSidesOfExactlyPlayersOf(setup.layout);
    game.take(DomainApplication::StartWithSetup{player, setup});
  }
};

}  // namespace orbital_game_domain_application
}  // namespace orbital
}  // namespace snake

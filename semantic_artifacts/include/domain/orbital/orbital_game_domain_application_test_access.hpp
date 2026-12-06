#pragma once

#include "domain/orbital/arena_authority.hpp"
#include "domain/orbital/orbital_game_domain_application.hpp"

namespace snake {
namespace orbital {
namespace orbital_game_domain_application {

/**
 * @brief Test setup seam of the Domain Application: start the game in a hand-picked world
 *
 * Part of neither interface. It is no interaction, since no player chooses the world, and no
 * execution input, since no production run of the game supplies one: a hand-picked world replaces
 * the Board Setup Policy's answer instead of supplying what the owners depend on but no counterpart
 * controls. It lives with the Domain Application only because it has to set the game's internal
 * state. It serves tests and reference traces, programs that play histories in a hand-picked world
 * to show what the owners make of them; a front end that plays the game has no use for it.
 *
 * Histories that start through this seam are reference-only: their starting world (board size, snake
 * starts, food) cannot be reached by driving the game, so they cannot be replayed against a
 * realization, which always starts in its initial state. Histories meant for comparison with a
 * realization start the game through the boundary, script the random source and use only the two
 * interfaces. After the start, a history through this seam uses the game only through its interfaces
 * as well.
 */
struct TestAccess {
  /**
   * @brief Begin the game in a given world instead of the Board Setup Policy's start layout
   *
   * Admitted as the Admission Policy decides, like the players' start, and reported through the
   * boundary like it: the views of the started game on the shared screen, or StartRejected to the
   * starting player's side with the views of the unchanged game on the shared screen.
   *
   * @param game The game to start
   * @param player The player who starts it
   * @param setup World at round start; its round identity names the game
   * @throws std::invalid_argument if the starting player has no side or the setup's players are not exactly the players
   *         with a side, before anything changes
   */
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

#pragma once

#include <map>
#include <optional>
#include <variant>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/identities.hpp"
#include "snake/key.hpp"

namespace snake {
namespace orbital_controls {

/**
 * Orbital Controls - keyboard input of the Orbital Orders terminal shell
 *
 * Imperative-shell helper without game meaning: each player enters the id of a food, as the shared screen shows it,
 * and submits that food's position as an order target.
 *   Player A: the digits 1 to 9 and 0
 *   Player B: the letters q to p, each for the digit above it; y and z both stand for 6, as keyboards swap them
 *   n starts a new game, Esc quits
 */

/**
 * @brief The food view of each player's side
 */
using PerPlayerFoodViews = std::map<PlayerId, orbital::game_boundary::FoodView>;

/**
 * @brief Position of the food a view knows by an id
 *
 * @param view A food view
 * @param id Any food id, also one no food holds
 * @return Position of the food holding the id in the view; nothing if no food in the view holds it
 */
std::optional<Point> positionOf(const orbital::game_boundary::FoodView& view, orbital::FoodId id);

/**
 * @brief Start a new game
 */
struct NewGame {};

/**
 * @brief Leave the program
 */
struct Quit {};

/**
 * @brief What a key asks the shell to do
 */
using Intent = std::variant<orbital::game_boundary::Submit, NewGame, Quit>;

/**
 * @brief Interpret a key
 *
 * @param per_player_food_views What each player can name by id, with one view for every player
 * @param key The pressed key
 * @return Intent of the key; nothing for an unbound key and for an id that names no food in the player's view
 */
std::optional<Intent> interpretKey(const PerPlayerFoodViews& per_player_food_views, const Key& key);

}  // namespace orbital_controls
}  // namespace snake

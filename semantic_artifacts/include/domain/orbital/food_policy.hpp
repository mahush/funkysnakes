#pragma once

namespace snake {
namespace orbital {
namespace food_policy {

/**
 * Orbital Food Policy - decides the food supply of an Orbital Orders round
 *
 * Stateless decision on how much food the board holds, from round start through every step, and on the ids food is
 * known by: how many there are and how long an eaten food's id is blocked. It places nothing and gives out no id; the
 * Arena Authority tops the food up to this amount.
 *
 * @esa role Domain Policy
 */

// Minimum number of food items on the board
constexpr int MIN_FOOD_COUNT = 5;

// Number of food ids, 0 to FOOD_ID_COUNT - 1; food beyond them has no id
constexpr int FOOD_ID_COUNT = 10;

// Steps after a food is eaten before its id may be given to other food, so a player who read the id has time to
// notice that it no longer names that food before it names another
constexpr int FOOD_ID_BLOCKED_STEPS = 2;

}  // namespace food_policy
}  // namespace orbital
}  // namespace snake

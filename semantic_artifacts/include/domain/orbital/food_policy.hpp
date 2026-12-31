#pragma once

namespace snake {
namespace orbital {
namespace food_policy {

/**
 * Orbital Food Policy - decides how much food the board holds at least, how many food ids there are and how long an
 * eaten food's id is blocked
 *
 * It does not place food (Arena Authority) or decide which food gets which id (Food Identity Authority).
 *
 * @esa role Domain Policy
 */

constexpr int MIN_FOOD_COUNT = 5;

constexpr int FOOD_ID_COUNT = 10;

constexpr int FOOD_ID_BLOCKED_STEPS = 2;

}  // namespace food_policy
}  // namespace orbital
}  // namespace snake

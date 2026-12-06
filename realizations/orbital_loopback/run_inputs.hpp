#pragma once

#include <chrono>
#include <vector>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/common/random_source.hpp"
#include "domain/orbital/identities.hpp"
#include "domain/orbital/pacing_policy.hpp"

namespace snake {
namespace orbital {
namespace loopback {

/**
 * Run inputs of the loopback realization: what a run plays, the same in the Platform Application and in the Domain
 * Application - the round, the seed of the owners' randomness, the players' taps at given times and how long the run
 * lasts
 *
 * Platform code: test tooling that states what a run plays and decides nothing of the product.
 */

/**
 * @brief The players a run plays, one device each
 */
const std::vector<PlayerId>& playersOfRun();

/**
 * @brief A player taps a target
 */
struct Tap {
  PlayerId player;
  Point target;
  std::chrono::milliseconds at;  // Since the start of the game
};

/**
 * @brief The predefined inputs of a run
 */
struct Inputs {
  RoundId round;
  unsigned random_seed;  // Of the randomness the owners draw from
  // Taps of the players of the run only (playersOfRun); played in time order, whatever their order here
  std::vector<Tap> taps;
  std::chrono::milliseconds until{pacing_policy::GAME_DURATION};  // How long after the start the run lasts; a tap
                                                                  // after that is not played
  PlayerId starter{PLAYER_A};                                     // The player of the run who starts the game
};

/**
 * @brief The taps a run plays, in time order: those up to the time it lasts; taps at the same time keep the order of
 *        the inputs
 *
 * @throws std::invalid_argument if a tap is of a player outside playersOfRun(), who has no device to tap on
 */
std::vector<Tap> tapsWithinRun(const Inputs& inputs);

/**
 * @brief Random source drawn from an engine seeded with the given seed: the same seed gives the same numbers
 */
RandomIntGeneratorFn makeSeededRandom(unsigned seed);

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

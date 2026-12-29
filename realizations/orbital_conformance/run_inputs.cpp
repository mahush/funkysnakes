#include "orbital_conformance/run_inputs.hpp"

#include <algorithm>
#include <iterator>
#include <memory>
#include <random>
#include <stdexcept>

#include "orbital_conformance/uniform_int.hpp"

namespace snake {
namespace orbital {
namespace conformance {

const std::vector<PlayerId>& playersOfRun() {
  static const std::vector<PlayerId> PLAYERS{PLAYER_A, PLAYER_B};
  return PLAYERS;
}

RandomIntGeneratorFn makeSeededRandom(unsigned seed) {
  const auto engine = std::make_shared<std::mt19937>(seed);
  return [engine](int min, int max) { return static_cast<int>(uniformInt(*engine, min, max)); };
}

std::vector<Tap> tapsWithinRun(const Inputs& inputs) {
  const std::vector<PlayerId>& players = playersOfRun();
  if (std::any_of(inputs.taps.begin(), inputs.taps.end(), [&players](const Tap& tap) {
        return std::find(players.begin(), players.end(), tap.player) == players.end();
      })) {
    throw std::invalid_argument{"a tap is of a player without a phone"};
  }
  std::vector<Tap> taps;
  std::copy_if(inputs.taps.begin(), inputs.taps.end(), std::back_inserter(taps), [&inputs](const Tap& tap) {
    return tap.at <= inputs.until;
  });
  std::stable_sort(taps.begin(), taps.end(), [](const Tap& lhs, const Tap& rhs) { return lhs.at < rhs.at; });
  return taps;
}

}  // namespace conformance
}  // namespace orbital
}  // namespace snake

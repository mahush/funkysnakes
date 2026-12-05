#include "orbital_loopback/run_inputs.hpp"

#include <algorithm>
#include <iterator>
#include <memory>
#include <random>

namespace snake {
namespace orbital {
namespace loopback {

const std::vector<PlayerId>& playersOfRun() {
  static const std::vector<PlayerId> PLAYERS{PLAYER_A, PLAYER_B};
  return PLAYERS;
}

RandomIntGeneratorFn makeSeededRandom(unsigned seed) {
  auto engine = std::make_shared<std::mt19937>(seed);
  return [engine](int min, int max) { return std::uniform_int_distribution<int>{min, max}(*engine); };
}

std::vector<Tap> tapsWithinRun(const Inputs& inputs) {
  std::vector<Tap> taps;
  std::copy_if(inputs.taps.begin(), inputs.taps.end(), std::back_inserter(taps), [&inputs](const Tap& tap) {
    return tap.at <= inputs.until;
  });
  std::stable_sort(taps.begin(), taps.end(), [](const Tap& lhs, const Tap& rhs) { return lhs.at < rhs.at; });
  return taps;
}

}  // namespace loopback
}  // namespace orbital
}  // namespace snake

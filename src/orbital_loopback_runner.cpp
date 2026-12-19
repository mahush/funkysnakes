// Orbital Orders loopback runner: plays one whole game of predefined taps in the Platform Application over the loopback
// platform simulation, plays the same taps in the Domain Application, and prints the realization's timeline, its link
// log and the comparison. A run is reproduced exactly by its seed and timing, alike with every standard library.
//
// Usage: orbital_loopback_runner [seed] [timing]
//   seed    Seed of the owners' randomness and of the timing variation (default 1)
//   timing  on-time  no lateness or delay
//           jitter   seeded lateness and delays within the timing contract (default)
//           late     jitter, and player A's first transmission takes a second to reach the host
//           ahead    jitter, and the host's step loop runs a step ahead of the phones (an integration fault)
//
// Exit code: 0 if the observations agree, or if they diverge for timing outside the contract; 1 if a run within the
// contract diverges; 2 for invalid arguments.

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "domain/orbital/pacing_policy.hpp"
#include "orbital_conformance/comparison.hpp"
#include "orbital_loopback/conformance_runs.hpp"

namespace {

using namespace snake;
using namespace snake::orbital;
using namespace snake::orbital::conformance;
using namespace snake::orbital::loopback;
namespace placement_link = placements::placement_link;
using std::chrono::milliseconds;

milliseconds atStep(int step) { return pacing_policy::timeOfStep(StepId{step}); }

// Both players tap on step boundaries and within steps, replace selections and chain handovers
Inputs makeGame(unsigned seed) {
  return Inputs{RoundId{1},
                seed,
                {
                    {PLAYER_A, Point{3, 11}, atStep(1)},
                    {PLAYER_B, Point{14, 20}, atStep(5) + milliseconds{37}},
                    {PLAYER_A, Point{24, 11}, atStep(23)},
                    {PLAYER_B, Point{2, 2}, atStep(45) + milliseconds{120}},
                    {PLAYER_A, Point{14, 11}, atStep(45) + milliseconds{120}},
                    {PLAYER_A, Point{2, 25}, atStep(130) + milliseconds{199}},
                    {PLAYER_B, Point{25, 25}, atStep(131) + milliseconds{60}},
                    {PLAYER_B, Point{10, 10}, atStep(590)},
                }};
}

std::optional<Timing> makeTiming(const std::string& name, unsigned seed) {
  Timing timing;
  timing.variation_seed = seed;
  if (name == "on-time") {
    return timing;
  }
  timing.max_timer_lateness = milliseconds{80};
  timing.max_step_lateness = milliseconds{150};
  timing.max_link_delay = milliseconds{110};
  if (name == "jitter") {
    return timing;
  }
  if (name == "late") {
    timing.link_delay_fn =
        [delayed = false](const placement_link::LinkMessage& message) mutable -> std::optional<milliseconds> {
      if (delayed || message.phone != PLAYER_A || !std::holds_alternative<OrderTransmitted>(message.message)) {
        return std::nullopt;
      }
      delayed = true;
      return milliseconds{1000};
    };
    return timing;
  }
  if (name == "ahead") {
    timing.step_clock_ahead = pacing_policy::STEP_INTERVAL;
    return timing;
  }
  return std::nullopt;
}

// The seed the argument spells, if it is a whole number a seed can hold
std::optional<unsigned> parseSeed(const std::string& text) {
  if (text.empty() || !std::all_of(text.begin(), text.end(), [](char c) { return c >= '0' && c <= '9'; })) {
    return std::nullopt;
  }
  errno = 0;
  const unsigned long value = std::strtoul(text.c_str(), nullptr, 10);
  if (errno == ERANGE || value > std::numeric_limits<unsigned>::max()) {
    return std::nullopt;
  }
  return static_cast<unsigned>(value);
}

// Print the lines under a title, at most the given number of them
void printSection(const std::string& title, const std::vector<std::string>& lines, std::size_t shown) {
  std::cout << "\n" << title << " (" << lines.size() << ")\n";
  for (std::size_t i = 0; i < lines.size() && i < shown; ++i) {
    std::cout << "  " << lines[i] << "\n";
  }
  if (lines.size() > shown) {
    std::cout << "  ... " << lines.size() - shown << " more\n";
  }
}

}  // namespace

int main(int argc, char* argv[]) {
  const std::optional<unsigned> seed = argc > 1 ? parseSeed(argv[1]) : std::optional<unsigned>{1U};
  if (!seed) {
    std::cerr << "invalid seed '" << argv[1] << "': use a whole number from 0 to "
              << std::numeric_limits<unsigned>::max() << "\n";
    return 2;
  }
  const std::string timing_name = argc > 2 ? argv[2] : "jitter";
  const std::optional<Timing> timing = makeTiming(timing_name, *seed);
  if (!timing) {
    std::cerr << "unknown timing '" << timing_name << "': use on-time, jitter, late or ahead\n";
    return 2;
  }

  const Inputs inputs = makeGame(*seed);
  const bool within_contract = keepsTimingContract(inputs, *timing);
  const Observations reference = playInDomainApplication(inputs);
  const auto [realization, diagnosis] = playInPlatformApplicationWithDiagnosis(inputs, *timing);
  const Comparison comparison = compare(reference, realization);

  std::cout << "seed " << *seed << ", timing " << timing_name << ", " << (within_contract ? "within" : "outside")
            << " the timing contract\n";
  constexpr std::size_t ALL = static_cast<std::size_t>(-1);
  constexpr std::size_t FIRST_DIVERGENCES = 20;  // Later ones mostly follow from the first
  printSection("timeline of the realization", describeTimeline(realization), ALL);
  printSection("host's record", describeHostRecord(diagnosis.host), ALL);
  printSection("link log", diagnosis.link_log, ALL);
  printSection("set aside", comparison.set_aside, ALL);
  printSection("divergences", comparison.divergences, FIRST_DIVERGENCES);
  std::cout << "\n" << (comparison.agrees() ? "identical observations" : "observations diverge") << "\n";
  return comparison.agrees() || !within_contract ? 0 : 1;
}

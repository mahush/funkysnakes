#pragma once

#include <chrono>

#include "orbital_conformance/observations.hpp"
#include "orbital_conformance/run_inputs.hpp"
#include "orbital_websocket/run_diagnosis.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * Real-time run - plays a scripted game on a WebSocket host and one test phone per player, in real time, and records
 * what the players did as it happened
 *
 * Platform code: test tooling that decides nothing of the product. The scripted players are the calling thread: for
 * each tap they wait for its time, read the game clock themselves and only then hand the tap to the phone. So the
 * recorded time is independent of what the phone makes of it, and playing the recorded inputs in the Domain Application
 * does not repeat a mistake of the phone.
 */

/**
 * @brief A run in real time
 */
struct RealTimeRun {
  conformance::Inputs recorded_inputs;  // The script with each tap at the time it happened
  conformance::Observations observations;
  RunDiagnosis diagnosis;
};

/**
 * @brief What is wrong with a run on purpose, for showing that the checks and the comparison reveal it; nothing by
 *        default
 */
struct Faults {
  std::chrono::milliseconds step_clock_ahead{0};  // The host's steps read the game clock this much ahead
  std::chrono::milliseconds start_delay{0};       // The start of the game reaches every phone this much late
};

/**
 * @brief Play a script in real time, which takes as long as the game lasts
 *
 * Admitted input: a script in which the taps and the end lie well inside their steps, so that they stay in them when
 * they come a little late, and whose taps come later than the transmission window, so that the start reached the
 * phones by then.
 *
 * After the run's last step the links deliver what is still on its way, for up to ten seconds.
 *
 * @throws std::invalid_argument if a tap is of a player outside playersOfRun()
 * @throws std::runtime_error if the phones cannot connect, or if the game does not start, with the links that failed
 */
RealTimeRun playInRealTime(const conformance::Inputs& script, const Faults& faults = {});

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

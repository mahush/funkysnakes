#pragma once

#include <chrono>
#include <string>
#include <vector>

#include "domain/common/players.hpp"
#include "domain/orbital/identities.hpp"
#include "orbital_websocket/link_end_log.hpp"
#include "orbital_websocket/step_timer.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * Run diagnosis - what the platform of a run in real time did beside what its ends showed, and whether it kept what
 * the Domain Application's observations are expected under
 *
 * Platform code: test tooling. The Link Delivery Guarantee and the Timing Assumption state what has to hold; this
 * measures a run and asks them. A run is compared with the Domain Application only once both checks find nothing, as
 * otherwise a late or lost message shows up as a divergence that does not name its cause.
 */

/**
 * @brief What one link carried in one direction, from the logs of its two ends
 */
struct LinkTraffic {
  std::string name;                  // From whom to whom
  std::vector<LoggedText> sent;      // In the order sent
  std::vector<LoggedText> received;  // In the order received
};

/**
 * @brief The firings of one placement's step timer
 */
struct TimerRecord {
  std::string name;  // Whose timer
  std::vector<FiringLateness> firings;
};

/**
 * @brief When a tap was to happen, happened and reached the phone's code, each since the start of the game
 */
struct TapRecord {
  PlayerId player;
  std::chrono::milliseconds scripted;
  std::chrono::milliseconds tapped;  // Read by the tapping player before any phone code ran
  std::chrono::milliseconds read_by_phone;
};

/**
 * @brief What the platform of a run did
 */
struct RunDiagnosis {
  std::chrono::milliseconds t0;            // Host game clock when the game started
  StepId last_step;                        // The last step of the run
  std::vector<std::string> link_failures;  // Why links failed
  std::vector<LinkTraffic> links;
  TimerRecord host_timer;
  std::vector<TimerRecord> phone_timers;
  std::vector<TapRecord> taps;
};

/**
 * @brief How the run broke the Link Delivery Guarantee or left a message undelivered
 *
 * The guarantee alone lets the last messages of a link be missing, as they may still be on their way. A finished run
 * waited for them, so here every message must have arrived.
 *
 * Texts are told apart by what they say: of equal ones the first sent counts as the first received.
 *
 * @return One line per violation; empty if every message was delivered once and in order
 */
std::vector<std::string> deliveryViolations(const RunDiagnosis& diagnosis);

/**
 * @brief How the run broke the Timing Assumption, or a tap left the step it was scripted for
 *
 * Every firing of a phone's timer counts as an opportunity's, also where the step has none. A tap whose time the
 * player and the phone read in different steps would be replayed in another step than it was played in.
 *
 * Admitted input: a diagnosis without delivery violations.
 *
 * @return One line per violation, with what was late, when it was due and when it came; empty if there is none
 */
std::vector<std::string> timingViolations(const RunDiagnosis& diagnosis);

/**
 * @brief The largest lateness and delay of the run beside the limits of the Timing Assumption, on one line
 */
std::string describeMargins(const RunDiagnosis& diagnosis);

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

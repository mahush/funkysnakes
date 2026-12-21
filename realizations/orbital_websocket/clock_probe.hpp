#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "orbital_websocket/link_message_codec.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * Clock probe - how the host measures a phone's reading of the host game clock: the texts of the probe and its answer,
 * and what the host reads from them
 *
 * Platform code without meaning: nothing the game does depends on a probe. A four-timestamp exchange (NTP-style) that
 * the host starts: it sends its game clock (t1); the phone answers at once with its reading when the probe arrived (t2)
 * and when it answered (t3); the host reads its game clock when the answer arrived (t4). If the probe and the answer
 * take equally long on their way, the phone's reading is ahead of the host game clock by ((t2 - t1) + (t3 - t4)) / 2;
 * however they share the round trip (t4 - t1) - (t3 - t2), the true offset is at most half of it away. The host reads
 * whole milliseconds, which adds up to one more.
 *
 * A probe is {"type": "clockProbe", "probedAtMs": t1}, an answer {"type": "clockProbeAnswer", "probedAtMs": t1,
 * "receivedAtMs": t2, "answeredAtMs": t3, "readsHostClock": true}. Before the phone reads the host game clock, it
 * answers with its own clock and false.
 */

/**
 * @brief Milliseconds with a fraction, as a phone reads its clock
 */
using FractionalMilliseconds = std::chrono::duration<double, std::milli>;

/**
 * @brief A phone's answer to a probe
 */
struct ClockProbeAnswer {
  std::chrono::milliseconds probed_at;  // t1: host game clock when the probe was sent, as the probe told
  FractionalMilliseconds received_at;   // t2: the phone's reading when the probe arrived
  FractionalMilliseconds answered_at;   // t3: the phone's reading when it answered
  bool reads_host_clock;                // Whether the phone read the host game clock; otherwise its own clock
};

/**
 * @brief How far a phone's reading is off, as the host measures it from one answer
 */
struct MeasuredOffset {
  std::chrono::milliseconds probed_at;  // t1
  FractionalMilliseconds offset;        // How far the phone's reading is ahead of the host game clock; negative behind
  FractionalMilliseconds round_trip;    // Time the probe and the answer were on their way, without the phone's
  bool reads_host_clock;                // As the answer told
};

/**
 * @brief What the host measured from the answers of one phone, for diagnosis
 */
struct ClockProbeLog {
  std::vector<MeasuredOffset> measured_offsets;  // In the order the answers arrived
  std::optional<std::string> failure;            // Why the host stopped probing the phone; empty while it probes
};

/**
 * @brief Encode a probe as JSON text
 *
 * @param probed_at Host game clock when the probe is sent
 */
std::string encodeClockProbe(std::chrono::milliseconds probed_at);

/**
 * @brief Decode a phone's answer to a probe
 *
 * @param text Any text
 * @return The answer, or why the text is none: no JSON object of the answer's type, or a field missing or of another
 *         kind; the times must be finite numbers, t1 an integer
 */
std::variant<ClockProbeAnswer, DecodingError> decodeClockProbeAnswer(const std::string& text);

/**
 * @brief How far the phone's reading is off, as an answer shows
 *
 * @param answer The phone's answer
 * @param answer_arrived_at t4: host game clock when the answer arrived
 */
MeasuredOffset measuredOffsetOf(const ClockProbeAnswer& answer, std::chrono::milliseconds answer_arrived_at);

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

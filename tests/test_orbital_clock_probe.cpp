#include <gtest/gtest.h>

#include <chrono>
#include <string>
#include <variant>

#include "orbital_websocket/clock_probe.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using std::chrono::milliseconds;

namespace {

// Why the text is no answer; empty if it is one
std::string decodingErrorOf(const std::string& text) {
  const std::variant<ClockProbeAnswer, DecodingError> decoded = decodeClockProbeAnswer(text);
  const auto* error = std::get_if<DecodingError>(&decoded);
  return error != nullptr ? error->reason : "";
}

}  // namespace

/// @section encodeClockProbe

TEST(ClockProbeTest, EncodesProbeWithHostGameClock) {
  // When: the host probes at 1234 ms
  const std::string text = encodeClockProbe(milliseconds{1234});

  // Then: the probe tells that time
  EXPECT_EQ(text, R"({"type":"clockProbe","probedAtMs":1234})");
}

/// @section decodeClockProbeAnswer

TEST(ClockProbeTest, DecodesAnswer) {
  // When: an answer with fractional readings of the host game clock is decoded
  const std::variant<ClockProbeAnswer, DecodingError> decoded = decodeClockProbeAnswer(
      R"({"type":"clockProbeAnswer","probedAtMs":1234,"receivedAtMs":1240.25,"answeredAtMs":1240.75,"readsHostClock":true})");

  // Then: it holds the times and that the phone read the host game clock
  const auto& answer = std::get<ClockProbeAnswer>(decoded);
  EXPECT_EQ(answer.probed_at, milliseconds{1234});
  EXPECT_DOUBLE_EQ(answer.received_at.count(), 1240.25);
  EXPECT_DOUBLE_EQ(answer.answered_at.count(), 1240.75);
  EXPECT_TRUE(answer.reads_host_clock);
}

TEST(ClockProbeTest, RefusesTextThatIsNoJsonObject) {
  // When: a text that is no JSON object is decoded
  const std::string reason = decodingErrorOf("[1234]");

  // Then: it is no answer
  EXPECT_EQ(reason, "the text is no JSON object");
}

TEST(ClockProbeTest, RefusesTextOfAnotherType) {
  // When: a probe is decoded as an answer
  const std::string reason = decodingErrorOf(R"({"type":"clockProbe","probedAtMs":1234})");

  // Then: it is no answer
  EXPECT_EQ(reason, "the text is no answer to a clock probe");
}

TEST(ClockProbeTest, RefusesAnswerWithoutReading) {
  // When: an answer without the time it was answered is decoded
  const std::string reason =
      decodingErrorOf(R"({"type":"clockProbeAnswer","probedAtMs":1234,"receivedAtMs":1240,"readsHostClock":true})");

  // Then: it names the missing field
  EXPECT_EQ(reason, R"("answeredAtMs" is missing)");
}

/// @brief The host sends whole milliseconds, so a fraction cannot be the time of its probe
TEST(ClockProbeTest, RefusesFractionalProbeTime) {
  // When: an answer whose probe time has a fraction is decoded
  const std::string reason = decodingErrorOf(
      R"({"type":"clockProbeAnswer","probedAtMs":1234.5,"receivedAtMs":1240,"answeredAtMs":1241,"readsHostClock":true})");

  // Then: it names the field
  EXPECT_EQ(reason, R"("probedAtMs" is no integer)");
}

TEST(ClockProbeTest, RefusesReadingThatIsNoNumber) {
  // When: an answer whose reading is a text is decoded
  const std::string reason = decodingErrorOf(
      R"({"type":"clockProbeAnswer","probedAtMs":1234,"receivedAtMs":"1240","answeredAtMs":1241,"readsHostClock":true})");

  // Then: it names the field
  EXPECT_EQ(reason, R"("receivedAtMs" is no number)");
}

/// @section measuredOffsetOf

/// @brief Probe and answer take 5.5 ms each and the phone reads 10 ms ahead, so it receives at 1000 + 5.5 + 10
TEST(ClockProbeTest, MeasuresOffsetAndRoundTripOfAnswer) {
  // When: the host reads an answer that took 1 ms at the phone
  const MeasuredOffset measured = measuredOffsetOf(
      ClockProbeAnswer{milliseconds{1000}, FractionalMilliseconds{1015.5}, FractionalMilliseconds{1016.5}, true},
      milliseconds{1012});

  // Then: the phone reads 10 ms ahead, and the round trip is 11 ms
  EXPECT_EQ(measured.probed_at, milliseconds{1000});
  EXPECT_DOUBLE_EQ(measured.offset.count(), 10.0);
  EXPECT_DOUBLE_EQ(measured.round_trip.count(), 11.0);
  EXPECT_TRUE(measured.reads_host_clock);
}

TEST(ClockProbeTest, MeasuresNegativeOffsetOfPhoneBehind) {
  // When: the host reads an answer of a phone 20 ms behind, with no time on the way
  const MeasuredOffset measured = measuredOffsetOf(
      ClockProbeAnswer{milliseconds{1000}, FractionalMilliseconds{980}, FractionalMilliseconds{980}, false},
      milliseconds{1000});

  // Then: the offset is negative, and that the phone read its own clock is kept
  EXPECT_DOUBLE_EQ(measured.offset.count(), -20.0);
  EXPECT_DOUBLE_EQ(measured.round_trip.count(), 0.0);
  EXPECT_FALSE(measured.reads_host_clock);
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

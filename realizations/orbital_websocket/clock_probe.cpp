#include "orbital_websocket/clock_probe.hpp"

#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>

namespace snake {
namespace orbital {
namespace websocket {

using std::chrono::milliseconds;

namespace {

using Json = nlohmann::json;
using OrderedJson = nlohmann::ordered_json;  // Writes the type first

constexpr const char* PROBE_TYPE = "clockProbe";
constexpr const char* ANSWER_TYPE = "clockProbeAnswer";

// Why a field of an answer cannot be read, as is_kind_fn tells of its value; empty if it can
template <typename TIsKindFn>
std::optional<DecodingError> problemOf(const Json& answer,
                                       const char* name,
                                       const TIsKindFn& is_kind_fn,
                                       const char* kind) {
  const auto field = answer.find(name);
  if (field == answer.end()) {
    return DecodingError{"\"" + std::string{name} + "\" is missing"};
  }
  if (!is_kind_fn(*field)) {
    return DecodingError{"\"" + std::string{name} + "\" is no " + kind};
  }
  return std::nullopt;
}

}  // namespace

std::string encodeClockProbe(milliseconds probed_at) {
  return OrderedJson{{"type", PROBE_TYPE}, {"probedAtMs", probed_at.count()}}.dump();
}

std::variant<ClockProbeAnswer, DecodingError> decodeClockProbeAnswer(const std::string& text) {
  const Json answer = Json::parse(text, nullptr, false);
  if (!answer.is_object()) {
    return DecodingError{"the text is no JSON object"};
  }
  const auto type = answer.find("type");
  if (type == answer.end() || *type != ANSWER_TYPE) {
    return DecodingError{"the text is no answer to a clock probe"};
  }
  const auto is_integer_fn = [](const Json& value) {
    // The library parses a positive integer as an unsigned one, which may be out of range
    return value.is_number_integer() &&
           (!value.is_number_unsigned() ||
            value.get<std::uint64_t>() <= static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max()));
  };
  const auto is_number_fn = [](const Json& value) { return value.is_number(); };  // JSON has no NaN or infinity
  const auto is_boolean_fn = [](const Json& value) { return value.is_boolean(); };
  std::optional<DecodingError> problem = problemOf(answer, "probedAtMs", is_integer_fn, "integer");
  problem = problem ? problem : problemOf(answer, "receivedAtMs", is_number_fn, "number");
  problem = problem ? problem : problemOf(answer, "answeredAtMs", is_number_fn, "number");
  problem = problem ? problem : problemOf(answer, "readsHostClock", is_boolean_fn, "boolean");
  if (problem) {
    return *problem;
  }
  return ClockProbeAnswer{milliseconds{answer["probedAtMs"].get<std::int64_t>()},
                          FractionalMilliseconds{answer["receivedAtMs"].get<double>()},
                          FractionalMilliseconds{answer["answeredAtMs"].get<double>()},
                          answer["readsHostClock"].get<bool>()};
}

MeasuredOffset measuredOffsetOf(const ClockProbeAnswer& answer, milliseconds answer_arrived_at) {
  const FractionalMilliseconds t1 = answer.probed_at;
  const FractionalMilliseconds t4 = answer_arrived_at;
  return MeasuredOffset{answer.probed_at,
                        ((answer.received_at - t1) + (answer.answered_at - t4)) / 2.0,
                        (t4 - t1) - (answer.answered_at - answer.received_at),
                        answer.reads_host_clock};
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

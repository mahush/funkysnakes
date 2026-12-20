// The JSON phone as a class of a JavaScript module, for Emscripten builds only:
//
//   const module = await createOrbitalPhone();
//   const phone = new module.JsonPhone("Player A", sendToHost, reportToPlayer);  // both take a text
//   const error = phone.receive(text);                                           // undefined if text is a message
//   phone.start(round);
//   phone.transmitAtDueOpportunities(hostTimeMs);
//   phone.submit(x, y, hostTimeMs);
//   phone.delete();
//
// Times are numbers of milliseconds on the host's game clock; a fraction is cut off, so that no time is reached early.
// A time that is not a finite number of at most Number.MAX_SAFE_INTEGER, and a player that is no valid UTF-8, are
// refused with a RangeError and a TypeError before the phone takes them.
//
// sendToHost and reportToPlayer must not throw, as the callbacks of the phone composition must not: an exception leaves
// the phone unusable. A page catches its own errors in them, e.g. fails its link to the host when a send fails.

#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <chrono>
#include <cmath>
#include <memory>
#include <nlohmann/json.hpp>
#include <optional>
#include <string>

#include "orbital_websocket/json_phone.hpp"

namespace {

using emscripten::val;
using snake::orbital::RoundId;
using snake::orbital::websocket::DecodingError;
using snake::orbital::websocket::JsonPhone;

// Largest number up to which JavaScript represents every whole number exactly: Number.MAX_SAFE_INTEGER
constexpr double MAX_SAFE_INTEGER = 9007199254740991.0;

// Throws the JavaScript error of the given constructor, such as RangeError
[[noreturn]] void throwJsError(const char* constructor, const std::string& message) {
  val::global(constructor).new_(message).throw_();
}

std::chrono::milliseconds toMilliseconds(double time_ms) {
  if (!std::isfinite(time_ms) || std::abs(time_ms) > MAX_SAFE_INTEGER) {
    throwJsError("RangeError", "a time is a finite number of milliseconds of at most Number.MAX_SAFE_INTEGER");
  }
  return std::chrono::milliseconds{static_cast<std::chrono::milliseconds::rep>(std::floor(time_ms))};
}

JsonPhone::TakeTextFn toTakeTextFn(const val& take_text_fn) {
  return [take_text_fn](const std::string& text) { take_text_fn(text); };
}

std::unique_ptr<JsonPhone> makeJsonPhone(const std::string& player,
                                         const val& send_to_host_fn,
                                         const val& report_to_player_fn) {
  try {
    nlohmann::json(player).dump();
  } catch (const nlohmann::json::type_error&) {
    throwJsError("TypeError", "a player is valid UTF-8");
  }
  return std::make_unique<JsonPhone>(player, toTakeTextFn(send_to_host_fn), toTakeTextFn(report_to_player_fn));
}

std::optional<std::string> receive(JsonPhone& phone, const std::string& text) {
  const std::optional<DecodingError> error = phone.receive(text);
  return error ? std::optional{error->reason} : std::nullopt;
}

void start(JsonPhone& phone, int round) { phone.start(RoundId{round}); }

void transmitAtDueOpportunities(JsonPhone& phone, double host_time_ms) {
  phone.transmitAtDueOpportunities(toMilliseconds(host_time_ms));
}

void submit(JsonPhone& phone, int x, int y, double host_time_ms) {
  phone.submit(snake::Point{x, y}, toMilliseconds(host_time_ms));
}

}  // namespace

EMSCRIPTEN_BINDINGS(orbital_phone) {
  emscripten::register_optional<std::string>();
  emscripten::class_<JsonPhone>("JsonPhone")
      .constructor(&makeJsonPhone)
      .function("receive", &receive)
      .function("start", &start)
      .function("transmitAtDueOpportunities", &transmitAtDueOpportunities)
      .function("submit", &submit);
}

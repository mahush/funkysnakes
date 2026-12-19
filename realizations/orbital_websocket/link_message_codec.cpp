#include "orbital_websocket/link_message_codec.hpp"

#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <type_traits>

namespace snake {
namespace orbital {
namespace websocket {

namespace {

// Read and written as different types: OrderedJson keeps the fields in the order they are written, but parsing into it
// takes time quadratic in the number of fields, which a text from a link may have any number of
using Json = nlohmann::json;
using OrderedJson = nlohmann::ordered_json;

// Thrown while a text is read and caught by decode(): the text is no message
struct UnreadableText : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// ============================================================================
// Reading the fields of a JSON object
// ============================================================================

UnreadableText makeUnreadableText(const char* field_name, const std::string& problem) {
  return UnreadableText{"\"" + std::string{field_name} + "\" " + problem};
}

const Json& fieldAt(const Json& object, const char* name) {
  const auto field = object.find(name);
  if (field == object.end()) {
    throw makeUnreadableText(name, "is missing");
  }
  return *field;
}

const Json& objectAt(const Json& object, const char* name) {
  const Json& field = fieldAt(object, name);
  if (!field.is_object()) {
    throw makeUnreadableText(name, "is no object");
  }
  return field;
}

std::string stringAt(const Json& object, const char* name) {
  const Json& field = fieldAt(object, name);
  if (!field.is_string()) {
    throw makeUnreadableText(name, "is no string");
  }
  return field.get<std::string>();
}

// The library converts fractions, booleans and numbers out of range to an integer without an error
template <typename TInteger>
TInteger integerAt(const Json& object, const char* name) {
  using Limits = std::numeric_limits<TInteger>;
  const Json& field = fieldAt(object, name);
  if (!field.is_number_integer()) {
    throw makeUnreadableText(name, "is no integer");
  }
  const bool in_range = field.is_number_unsigned()
                            ? field.get<std::uint64_t>() <= static_cast<std::uint64_t>(Limits::max())
                            : field.get<std::int64_t>() >= Limits::min() && field.get<std::int64_t>() <= Limits::max();
  if (!in_range) {
    throw makeUnreadableText(name, "is out of range");
  }
  return field.get<TInteger>();
}

// RoundId, OrderNumber, StepId or FoodId
template <typename TId>
TId idAt(const Json& object, const char* name) {
  return TId{integerAt<int>(object, name)};
}

template <typename TId>
std::optional<TId> optionalIdAt(const Json& object, const char* name) {
  if (fieldAt(object, name).is_null()) {
    return std::nullopt;
  }
  return idAt<TId>(object, name);
}

Point pointAt(const Json& object, const char* name) {
  const Json& point = objectAt(object, name);
  return Point{integerAt<int>(point, "x"), integerAt<int>(point, "y")};
}

// ============================================================================
// Writing values
// ============================================================================

template <typename TId>
OrderedJson toJson(const std::optional<TId>& id) {
  return id ? OrderedJson(id->value) : OrderedJson(nullptr);
}

OrderedJson toJson(const Point& point) { return OrderedJson::object({{"x", point.x}, {"y", point.y}}); }

// ============================================================================
// The facts: each one's type name, and its fields written and read
// ============================================================================

template <typename TFact>
struct Format;

template <>
struct Format<game_boundary::Start> {
  static constexpr const char* TYPE = "start";

  static OrderedJson write(const game_boundary::Start& start) {
    return OrderedJson::object({{"player", start.player}, {"round", start.round.value}});
  }

  static game_boundary::Start read(const Json& fields) {
    return game_boundary::Start{stringAt(fields, "player"), idAt<RoundId>(fields, "round")};
  }
};

template <>
struct Format<OrderSubmitted> {
  static constexpr const char* TYPE = "orderSubmitted";

  static OrderedJson write(const OrderSubmitted& submitted) {
    return OrderedJson::object({{"round", submitted.round.value},
                                {"order", submitted.order.value},
                                {"player", submitted.player},
                                {"target", toJson(submitted.target)},
                                {"submittedAt", submitted.submitted_at.value},
                                {"replaced", toJson(submitted.replaced)}});
  }

  static OrderSubmitted read(const Json& fields) {
    return OrderSubmitted{idAt<RoundId>(fields, "round"),
                          idAt<OrderNumber>(fields, "order"),
                          stringAt(fields, "player"),
                          pointAt(fields, "target"),
                          idAt<StepId>(fields, "submittedAt"),
                          optionalIdAt<OrderNumber>(fields, "replaced")};
  }
};

template <>
struct Format<OrderTransmitted> {
  static constexpr const char* TYPE = "orderTransmitted";

  static OrderedJson write(const OrderTransmitted& transmitted) {
    return OrderedJson::object({{"round", transmitted.round.value},
                                {"order", transmitted.order.value},
                                {"player", transmitted.player},
                                {"target", toJson(transmitted.target)},
                                {"submittedAt", transmitted.submitted_at.value},
                                {"transmittedAt", transmitted.transmitted_at.value},
                                {"replaced", toJson(transmitted.replaced)}});
  }

  static OrderTransmitted read(const Json& fields) {
    return OrderTransmitted{idAt<RoundId>(fields, "round"),
                            idAt<OrderNumber>(fields, "order"),
                            stringAt(fields, "player"),
                            pointAt(fields, "target"),
                            idAt<StepId>(fields, "submittedAt"),
                            idAt<StepId>(fields, "transmittedAt"),
                            optionalIdAt<OrderNumber>(fields, "replaced")};
  }
};

// ============================================================================
// Messages: one of several facts, told apart by the type name
// ============================================================================

template <typename... TFacts>
std::string encodeMessage(const std::variant<TFacts...>& message) {
  return std::visit(
      [](const auto& fact) {
        using FactFormat = Format<std::decay_t<decltype(fact)>>;
        OrderedJson json = OrderedJson::object({{"type", FactFormat::TYPE}});
        json.update(FactFormat::write(fact));
        return json.dump();
      },
      message);
}

// The message with the fact of the given kind; empty if the type names another one
template <typename TFact, typename TMessage>
std::optional<TMessage> readIfNamed(const std::string& type, const Json& json) {
  if (type != Format<TFact>::TYPE) {
    return std::nullopt;
  }
  try {
    return Format<TFact>::read(json);
  } catch (const UnreadableText& error) {
    throw UnreadableText{type + ": " + error.what()};
  }
}

template <typename TMessage>
struct MessageReader;

template <typename... TFacts>
struct MessageReader<std::variant<TFacts...>> {
  static std::variant<TFacts...> read(const std::string& text) {
    const Json json = Json::parse(text, nullptr, false);
    if (!json.is_object()) {
      throw UnreadableText{"the text is no JSON object"};
    }
    const std::string type = stringAt(json, "type");
    std::optional<std::variant<TFacts...>> message;
    // Tries one kind of fact after another until the type names it
    static_cast<void>(((message = readIfNamed<TFacts, std::variant<TFacts...>>(type, json)) || ...));
    if (!message) {
      throw UnreadableText{"no message of this direction has the type \"" + type + "\""};
    }
    return *message;
  }
};

template <typename TMessage>
std::variant<TMessage, DecodingError> decode(const std::string& text) {
  try {
    return MessageReader<TMessage>::read(text);
  } catch (const UnreadableText& error) {
    return DecodingError{error.what()};
  }
}

}  // namespace

std::string encode(const PhoneToHostMessage& message) { return encodeMessage(message); }

std::variant<PhoneToHostMessage, DecodingError> decodePhoneToHost(const std::string& text) {
  return decode<PhoneToHostMessage>(text);
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

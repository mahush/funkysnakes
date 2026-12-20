#include "orbital_websocket/link_message_codec.hpp"

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <nlohmann/json.hpp>
#include <optional>
#include <stdexcept>
#include <type_traits>

namespace snake {
namespace orbital {
namespace websocket {

using game_boundary::FoodView;
using game_boundary::HandoverProspectView;
using game_boundary::StartRejected;
using game_boundary::StartRejectionReason;
using placements::placement_link::GameStarted;
using round_authority::HandoverProspect;
using round_authority::RoundConcluded;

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
// Names of enum values
// ============================================================================

constexpr std::array<StartRejectionReason, 1> START_REJECTION_REASONS{StartRejectionReason::ALREADY_STARTED};

const char* nameOf(StartRejectionReason reason) {
  switch (reason) {
    case StartRejectionReason::ALREADY_STARTED:
      return "alreadyStarted";
  }
  throw std::invalid_argument{"no start rejection reason"};
}

constexpr std::array<HandoverProspect, 3> HANDOVER_PROSPECTS{
    HandoverProspect::NONE, HandoverProspect::CHOOSE_NOW, HandoverProspect::SUCCESSOR_READY};

const char* nameOf(HandoverProspect prospect) {
  switch (prospect) {
    case HandoverProspect::NONE:
      return "none";
    case HandoverProspect::CHOOSE_NOW:
      return "chooseNow";
    case HandoverProspect::SUCCESSOR_READY:
      return "successorReady";
  }
  throw std::invalid_argument{"no handover prospect"};
}

const char* nameOf(game_boundary::SubmissionRejectionReason reason) {
  switch (reason) {
    case game_boundary::SubmissionRejectionReason::NOT_STARTED:
      return "notStarted";
    case game_boundary::SubmissionRejectionReason::CONCLUDED:
      return "concluded";
  }
  throw std::invalid_argument{"no submission rejection reason"};
}

// The one of the values that the field names
template <typename TEnum, std::size_t COUNT>
TEnum enumAt(const Json& object, const char* name, const std::array<TEnum, COUNT>& values) {
  const std::string value_name = stringAt(object, name);
  for (const TEnum value : values) {
    if (value_name == nameOf(value)) {
      return value;
    }
  }
  throw makeUnreadableText(name, "has the unknown value \"" + value_name + "\"");
}

// ============================================================================
// Writing values
// ============================================================================

template <typename TId>
OrderedJson toJson(const std::optional<TId>& id) {
  return id ? OrderedJson(id->value) : OrderedJson(nullptr);
}

OrderedJson toJson(const Point& point) { return OrderedJson::object({{"x", point.x}, {"y", point.y}}); }

OrderedJson toJson(const Order& order) {
  return OrderedJson::object({{"round", order.round.value},
                              {"id", order.id.value},
                              {"player", order.player},
                              {"target", toJson(order.target)}});
}

OrderedJson toJson(const order_selection_authority::Selection& selection) {
  return OrderedJson::object({{"order", toJson(selection.order)},
                              {"submittedAt", selection.submitted_at.value},
                              {"replaced", toJson(selection.replaced)}});
}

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

template <>
struct Format<StartRejected> {
  static constexpr const char* TYPE = "startRejected";

  static OrderedJson write(const StartRejected& rejected) {
    return OrderedJson::object({{"player", rejected.player}, {"reason", nameOf(rejected.reason)}});
  }

  static StartRejected read(const Json& fields) {
    return StartRejected{stringAt(fields, "player"), enumAt(fields, "reason", START_REJECTION_REASONS)};
  }
};

template <>
struct Format<HandoverProspectView> {
  static constexpr const char* TYPE = "handoverProspectView";

  static OrderedJson write(const HandoverProspectView& view) {
    return OrderedJson::object(
        {{"player", view.player}, {"step", view.step.value}, {"prospect", nameOf(view.prospect)}});
  }

  static HandoverProspectView read(const Json& fields) {
    return HandoverProspectView{
        stringAt(fields, "player"), idAt<StepId>(fields, "step"), enumAt(fields, "prospect", HANDOVER_PROSPECTS)};
  }
};

template <>
struct Format<FoodView> {
  static constexpr const char* TYPE = "foodView";

  static OrderedJson write(const FoodView& view) {
    OrderedJson food = OrderedJson::array();
    for (const auto& [id, position] : view.food) {
      food.push_back(OrderedJson::object({{"id", id.value}, {"position", toJson(position)}}));
    }
    return OrderedJson::object({{"food", food}});
  }

  static FoodView read(const Json& fields) {
    const Json& food = fieldAt(fields, "food");
    if (!food.is_array()) {
      throw makeUnreadableText("food", "is no list");
    }
    FoodView view;
    for (const Json& item : food) {
      const FoodId id = idAt<FoodId>(item, "id");
      const bool is_new = view.food.emplace(id, pointAt(item, "position")).second;
      if (!is_new) {
        throw makeUnreadableText("food", "lists an id twice");
      }
    }
    return view;
  }
};

template <>
struct Format<GameStarted> {
  static constexpr const char* TYPE = "gameStarted";

  static OrderedJson write(const GameStarted& started) {
    return OrderedJson::object(
        {{"round", started.round.value},
         {"t0Ms", started.t0.count()},
         {"prospect", started.prospect ? Format<HandoverProspectView>::write(*started.prospect) : OrderedJson(nullptr)},
         {"foodView", Format<FoodView>::write(started.food_view)}});
  }

  static GameStarted read(const Json& fields) {
    return GameStarted{idAt<RoundId>(fields, "round"),
                       std::chrono::milliseconds{integerAt<std::chrono::milliseconds::rep>(fields, "t0Ms")},
                       prospectAt(fields),
                       Format<FoodView>::read(objectAt(fields, "foodView"))};
  }

 private:
  static std::optional<HandoverProspectView> prospectAt(const Json& fields) {
    if (fieldAt(fields, "prospect").is_null()) {
      return std::nullopt;
    }
    return Format<HandoverProspectView>::read(objectAt(fields, "prospect"));
  }
};

template <>
struct Format<RoundConcluded> {
  static constexpr const char* TYPE = "roundConcluded";

  static OrderedJson write(const RoundConcluded& concluded) {
    const std::optional<PlayerId>& winner = concluded.result.winner;
    return OrderedJson::object(
        {{"round", concluded.round.value},
         {"result", OrderedJson::object({{"winner", winner ? OrderedJson(*winner) : OrderedJson(nullptr)}})}});
  }

  static RoundConcluded read(const Json& fields) {
    return RoundConcluded{idAt<RoundId>(fields, "round"),
                          round_authority::Result{winnerAt(objectAt(fields, "result"))}};
  }

 private:
  static std::optional<PlayerId> winnerAt(const Json& result) {
    if (fieldAt(result, "winner").is_null()) {
      return std::nullopt;
    }
    return stringAt(result, "winner");
  }
};

// A phone's reports the link does not carry: written only

template <>
struct Format<game_boundary::SubmissionAccepted> {
  static constexpr const char* TYPE = "submissionAccepted";

  static OrderedJson write(const game_boundary::SubmissionAccepted& accepted) {
    return OrderedJson::object(
        {{"player", accepted.player}, {"order", accepted.order.value}, {"submittedAt", accepted.submitted_at.value}});
  }
};

template <>
struct Format<game_boundary::SubmissionRejected> {
  static constexpr const char* TYPE = "submissionRejected";

  static OrderedJson write(const game_boundary::SubmissionRejected& rejected) {
    return OrderedJson::object({{"player", rejected.player}, {"reason", nameOf(rejected.reason)}});
  }
};

template <>
struct Format<game_boundary::SelectionView> {
  static constexpr const char* TYPE = "selectionView";

  static OrderedJson write(const game_boundary::SelectionView& view) {
    return OrderedJson::object({{"player", view.player},
                                {"selection", view.selection ? toJson(*view.selection) : OrderedJson(nullptr)},
                                {"step", view.step.value},
                                {"opportunityOfSubmission", view.opportunity_of_submission.value},
                                {"stepIntervalMs", view.step_interval.count()}});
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

std::string encode(const HostToPhoneMessage& message) { return encodeMessage(message); }

std::string encode(const PhoneReport& report) { return encodeMessage(report); }

std::variant<PhoneToHostMessage, DecodingError> decodePhoneToHost(const std::string& text) {
  return decode<PhoneToHostMessage>(text);
}

std::variant<HostToPhoneMessage, DecodingError> decodeHostToPhone(const std::string& text) {
  return decode<HostToPhoneMessage>(text);
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

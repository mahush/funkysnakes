#include <gtest/gtest.h>

#include <optional>
#include <string>
#include <variant>

#include "orbital_websocket/link_message_codec.hpp"
#include "test_printers.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using game_boundary::Start;

namespace {

// The fact of the given kind a phone's text carries; throws if the text carries none
template <typename TFact>
TFact decodedByHost(const std::string& text) {
  return std::get<TFact>(std::get<PhoneToHostMessage>(decodePhoneToHost(text)));
}

// A text that is no message, and why
struct UndecodableText {
  std::string name;
  std::string text;
  std::string reason;
};

std::string nameOf(const ::testing::TestParamInfo<UndecodableText>& info) { return info.param.name; }

}  // namespace

/// @section websocket::encode, phone to host
///
/// The expected texts are the format itself: a phone that is not written in C++ reads and writes the same ones.

TEST(OrbitalLinkMessageCodec, EncodesStart) {
  // When: A start is encoded
  const std::string text = encode(Start{PLAYER_A, RoundId{1}});

  // Then: The text names it and its fields
  EXPECT_EQ(text, R"({"type":"start","player":"Player A","round":1})");
}

TEST(OrbitalLinkMessageCodec, EncodesOrderSubmitted) {
  // When: A submission record that replaced no order is encoded
  const std::string text =
      encode(OrderSubmitted{RoundId{1}, OrderNumber{2}, PLAYER_A, Point{12, 8}, StepId{7}, std::nullopt});

  // Then: The text names it and its fields, the empty one as null
  EXPECT_EQ(text,
            R"({"type":"orderSubmitted","round":1,"order":2,"player":"Player A","target":{"x":12,"y":8},)"
            R"("submittedAt":7,"replaced":null})");
}

TEST(OrbitalLinkMessageCodec, EncodesOrderTransmitted) {
  // When: A transmission record that replaced an order is encoded
  const std::string text = encode(
      OrderTransmitted{RoundId{1}, OrderNumber{2}, PLAYER_A, Point{12, 8}, StepId{7}, StepId{10}, OrderNumber{1}});

  // Then: The text names it and its fields
  EXPECT_EQ(text,
            R"({"type":"orderTransmitted","round":1,"order":2,"player":"Player A","target":{"x":12,"y":8},)"
            R"("submittedAt":7,"transmittedAt":10,"replaced":1})");
}

/// @section websocket::decodePhoneToHost

TEST(OrbitalLinkMessageCodec, DecodesStartAsEncoded) {
  // When: An encoded start is decoded
  const Start decoded = decodedByHost<Start>(encode(Start{PLAYER_B, RoundId{3}}));

  // Then: It is the same start
  EXPECT_EQ(decoded.player, PLAYER_B);
  EXPECT_EQ(decoded.round, RoundId{3});
}

TEST(OrbitalLinkMessageCodec, DecodesOrderSubmittedAsEncoded) {
  // When: An encoded submission record that replaced an order is decoded
  const OrderSubmitted submitted{RoundId{1}, OrderNumber{2}, PLAYER_A, Point{12, 8}, StepId{7}, OrderNumber{1}};
  const OrderSubmitted decoded = decodedByHost<OrderSubmitted>(encode(submitted));

  // Then: It is the same record
  EXPECT_EQ(decoded, submitted);
}

TEST(OrbitalLinkMessageCodec, DecodesOrderSubmittedWithoutReplacedOrderAsEncoded) {
  // When: An encoded submission record that replaced no order is decoded
  const OrderSubmitted submitted{RoundId{1}, OrderNumber{2}, PLAYER_A, Point{12, 8}, StepId{7}, std::nullopt};
  const OrderSubmitted decoded = decodedByHost<OrderSubmitted>(encode(submitted));

  // Then: It is the same record
  EXPECT_EQ(decoded, submitted);
}

TEST(OrbitalLinkMessageCodec, DecodesOrderTransmittedAsEncoded) {
  // When: An encoded transmission record that replaced an order is decoded
  const OrderTransmitted transmitted{
      RoundId{1}, OrderNumber{2}, PLAYER_A, Point{12, 8}, StepId{7}, StepId{10}, OrderNumber{1}};
  const OrderTransmitted decoded = decodedByHost<OrderTransmitted>(encode(transmitted));

  // Then: It is the same record
  EXPECT_EQ(decoded, transmitted);
}

TEST(OrbitalLinkMessageCodec, DecodesOrderTransmittedWithoutReplacedOrderAsEncoded) {
  // When: An encoded transmission record that replaced no order is decoded
  const OrderTransmitted transmitted{
      RoundId{1}, OrderNumber{2}, PLAYER_A, Point{12, 8}, StepId{7}, StepId{10}, std::nullopt};
  const OrderTransmitted decoded = decodedByHost<OrderTransmitted>(encode(transmitted));

  // Then: It is the same record
  EXPECT_EQ(decoded, transmitted);
}

TEST(OrbitalLinkMessageCodec, IgnoresFurtherFields) {
  // When: A start with a field the format does not have is decoded
  const Start decoded = decodedByHost<Start>(R"({"type":"start","player":"Player A","round":1,"color":"red"})");

  // Then: It is the start its other fields state
  EXPECT_EQ(decoded.player, PLAYER_A);
  EXPECT_EQ(decoded.round, RoundId{1});
}

class OrbitalLinkMessageCodecPhoneToHost : public ::testing::TestWithParam<UndecodableText> {};

TEST_P(OrbitalLinkMessageCodecPhoneToHost, TellsWhyTextIsNoMessage) {
  // When: The text is decoded
  const auto decoded = decodePhoneToHost(GetParam().text);

  // Then: There is no message but the reason
  ASSERT_TRUE(std::holds_alternative<DecodingError>(decoded));
  EXPECT_EQ(std::get<DecodingError>(decoded).reason, GetParam().reason);
}

INSTANTIATE_TEST_SUITE_P(
    UndecodableTexts,
    OrbitalLinkMessageCodecPhoneToHost,
    ::testing::Values(
        UndecodableText{"Empty", "", "the text is no JSON object"},
        UndecodableText{"CutOff", R"({"type":"start","player":"Pla)", "the text is no JSON object"},
        UndecodableText{"Array", R"(["start"])", "the text is no JSON object"},
        UndecodableText{"NoType", R"({"player":"Player A","round":1})", R"("type" is missing)"},
        UndecodableText{"TypeNoString", R"({"type":1})", R"("type" is no string)"},
        UndecodableText{
            "UnknownType", R"({"type":"restart"})", R"(no message of this direction has the type "restart")"},
        UndecodableText{"MissingField", R"({"type":"start","player":"Player A"})", R"(start: "round" is missing)"},
        UndecodableText{
            "StringExpected", R"({"type":"start","player":1,"round":1})", R"(start: "player" is no string)"},
        UndecodableText{"IntegerExpected",
                        R"({"type":"start","player":"Player A","round":"1"})",
                        R"(start: "round" is no integer)"},
        UndecodableText{
            "Fraction", R"({"type":"start","player":"Player A","round":1.5})", R"(start: "round" is no integer)"},
        UndecodableText{
            "Boolean", R"({"type":"start","player":"Player A","round":true})", R"(start: "round" is no integer)"},
        UndecodableText{"IntegerTooLarge",
                        R"({"type":"start","player":"Player A","round":2147483648})",
                        R"(start: "round" is out of range)"},
        UndecodableText{"IntegerTooSmall",
                        R"({"type":"start","player":"Player A","round":-2147483649})",
                        R"(start: "round" is out of range)"},
        UndecodableText{"ObjectExpected",
                        R"({"type":"orderSubmitted","round":1,"order":2,"player":"Player A","target":12,)"
                        R"("submittedAt":7,"replaced":null})",
                        R"(orderSubmitted: "target" is no object)"},
        UndecodableText{"OmittedInsteadOfNull",
                        R"({"type":"orderSubmitted","round":1,"order":2,"player":"Player A",)"
                        R"("target":{"x":12,"y":8},"submittedAt":7})",
                        R"(orderSubmitted: "replaced" is missing)"}),
    nameOf);

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

#include <gtest/gtest.h>

#include <chrono>
#include <limits>
#include <optional>
#include <string>
#include <variant>

#include "domain/orbital/board_setup_policy.hpp"
#include "domain/orbital/food_policy.hpp"
#include "orbital_websocket/link_message_codec.hpp"
#include "test_printers.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using game_boundary::FoodView;
using game_boundary::HandoverProspectView;
using game_boundary::SelectionView;
using game_boundary::Start;
using game_boundary::StartRejected;
using game_boundary::StartRejectionReason;
using game_boundary::SubmissionAccepted;
using game_boundary::SubmissionRejected;
using game_boundary::SubmissionRejectionReason;
using placements::placement_link::GameStarted;
using round_authority::HandoverProspect;
using round_authority::Result;
using round_authority::RoundConcluded;
using std::chrono::milliseconds;

namespace {

// The fact of the given kind a phone's text carries; throws if the text carries none
template <typename TFact>
TFact decodedByHost(const std::string& text) {
  return std::get<TFact>(std::get<PhoneToHostMessage>(decodePhoneToHost(text)));
}

// The fact of the given kind the host's text carries; throws if the text carries none
template <typename TFact>
TFact decodedByPhone(const std::string& text) {
  return std::get<TFact>(std::get<HostToPhoneMessage>(decodeHostToPhone(text)));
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
        UndecodableText{"MessageOfTheHost",
                        R"({"type":"foodView","food":[]})",
                        R"(no message of this direction has the type "foodView")"},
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

/// @section websocket::encode, host to phone

TEST(OrbitalLinkMessageCodec, EncodesGameStarted) {
  // When: A game start with a prospect and food is encoded
  const std::string text = encode(GameStarted{RoundId{1},
                                              milliseconds{5200},
                                              HandoverProspectView{PLAYER_A, StepId{0}, HandoverProspect::NONE},
                                              FoodView{{{FoodId{3}, Point{12, 8}}}}});

  // Then: The text names it and its fields, the views nested without a type
  EXPECT_EQ(text,
            R"({"type":"gameStarted","round":1,"t0Ms":5200,)"
            R"("prospect":{"player":"Player A","step":0,"prospect":"none"},)"
            R"("foodView":{"food":[{"id":3,"position":{"x":12,"y":8}}]}})");
}

TEST(OrbitalLinkMessageCodec, EncodesStartRejected) {
  // When: A rejected start is encoded
  const std::string text = encode(StartRejected{PLAYER_A, StartRejectionReason::ALREADY_STARTED});

  // Then: The text names it and its fields
  EXPECT_EQ(text, R"({"type":"startRejected","player":"Player A","reason":"alreadyStarted"})");
}

TEST(OrbitalLinkMessageCodec, EncodesHandoverProspectView) {
  // When: A handover prospect is encoded
  const std::string text = encode(HandoverProspectView{PLAYER_A, StepId{7}, HandoverProspect::CHOOSE_NOW});

  // Then: The text names it and its fields
  EXPECT_EQ(text, R"({"type":"handoverProspectView","player":"Player A","step":7,"prospect":"chooseNow"})");
}

TEST(OrbitalLinkMessageCodec, EncodesFoodView) {
  // When: A view of two foods is encoded
  const std::string text = encode(FoodView{{{FoodId{0}, Point{1, 2}}, {FoodId{3}, Point{12, 8}}}});

  // Then: The text lists them by id
  EXPECT_EQ(text,
            R"({"type":"foodView","food":[{"id":0,"position":{"x":1,"y":2}},{"id":3,"position":{"x":12,"y":8}}]})");
}

TEST(OrbitalLinkMessageCodec, EncodesRoundConcluded) {
  // When: A round that ended in a draw is encoded
  const std::string text = encode(RoundConcluded{RoundId{1}, Result{std::nullopt}});

  // Then: The text names it and its fields, the missing winner as null
  EXPECT_EQ(text, R"({"type":"roundConcluded","round":1,"result":{"winner":null}})");
}

/// @section websocket::encode, phone reports

TEST(OrbitalLinkMessageCodec, EncodesSubmissionAccepted) {
  // When: an accepted submission is encoded
  const std::string text = encode(PhoneReport{SubmissionAccepted{PLAYER_A, OrderNumber{2}, StepId{7}}});

  // Then: the text names it and its fields
  EXPECT_EQ(text, R"({"type":"submissionAccepted","player":"Player A","order":2,"submittedAt":7})");
}

TEST(OrbitalLinkMessageCodec, EncodesSubmissionRejected) {
  // When: a submission rejected after the conclusion is encoded
  const std::string text = encode(PhoneReport{SubmissionRejected{PLAYER_A, SubmissionRejectionReason::CONCLUDED}});

  // Then: the text names it, its player and its reason
  EXPECT_EQ(text, R"({"type":"submissionRejected","player":"Player A","reason":"concluded"})");
}

TEST(OrbitalLinkMessageCodec, EncodesSelectionView) {
  // When: the view of a selection that replaced order 1 is encoded
  const std::string text = encode(PhoneReport{
      SelectionView{PLAYER_A,
                    order_selection_authority::Selection{
                        Order{RoundId{1}, OrderNumber{2}, PLAYER_A, Point{12, 8}}, StepId{7}, OrderNumber{1}},
                    StepId{7},
                    StepId{21},
                    milliseconds{200}}});

  // Then: the text names it and its fields, the selection with its order
  EXPECT_EQ(text,
            R"({"type":"selectionView","player":"Player A","selection":{"order":{"round":1,"id":2,"player":"Player A",)"
            R"("target":{"x":12,"y":8}},"submittedAt":7,"replaced":1},"step":7,"opportunityOfSubmission":21,)"
            R"("stepIntervalMs":200})");
}

TEST(OrbitalLinkMessageCodec, EncodesSelectionViewWithoutSelection) {
  // When: the view of a player without a selection is encoded
  const std::string text =
      encode(PhoneReport{SelectionView{PLAYER_A, std::nullopt, StepId{1}, StepId{21}, milliseconds{200}}});

  // Then: the selection is null
  EXPECT_EQ(text,
            R"({"type":"selectionView","player":"Player A","selection":null,"step":1,"opportunityOfSubmission":21,)"
            R"("stepIntervalMs":200})");
}

/// @section websocket::decodeHostToPhone

TEST(OrbitalLinkMessageCodec, DecodesGameStartedAsEncoded) {
  // When: An encoded game start with a prospect and food is decoded
  const HandoverProspectView prospect{PLAYER_A, StepId{0}, HandoverProspect::NONE};
  const FoodView food_view{{{FoodId{0}, Point{1, 2}}, {FoodId{3}, Point{12, 8}}}};
  const GameStarted decoded =
      decodedByPhone<GameStarted>(encode(GameStarted{RoundId{3}, milliseconds{5200}, prospect, food_view}));

  // Then: It is the same game start
  EXPECT_EQ(decoded.round, RoundId{3});
  EXPECT_EQ(decoded.t0, milliseconds{5200});
  EXPECT_EQ(decoded.prospect, prospect);
  EXPECT_EQ(decoded.food_view, food_view);
}

TEST(OrbitalLinkMessageCodec, DecodesGameStartedWithoutProspectAndFoodAsEncoded) {
  // When: An encoded game start without a prospect and food is decoded
  const GameStarted decoded =
      decodedByPhone<GameStarted>(encode(GameStarted{RoundId{3}, milliseconds{5200}, std::nullopt, FoodView{}}));

  // Then: It has neither
  EXPECT_EQ(decoded.prospect, std::nullopt);
  EXPECT_EQ(decoded.food_view, FoodView{});
}

/// @brief A host clock that runs for weeks exceeds the range of the other numbers
TEST(OrbitalLinkMessageCodec, DecodesLateGameStartAsEncoded) {
  // When: An encoded game start far beyond 2^31 ms is decoded
  const GameStarted decoded = decodedByPhone<GameStarted>(
      encode(GameStarted{RoundId{1}, milliseconds{1'700'000'000'000}, std::nullopt, FoodView{}}));

  // Then: The time is the same
  EXPECT_EQ(decoded.t0, milliseconds{1'700'000'000'000});
}

TEST(OrbitalLinkMessageCodec, DecodesStartRejectedAsEncoded) {
  // When: An encoded rejected start is decoded
  const StartRejected decoded =
      decodedByPhone<StartRejected>(encode(StartRejected{PLAYER_B, StartRejectionReason::ALREADY_STARTED}));

  // Then: It is the same rejection
  EXPECT_EQ(decoded.player, PLAYER_B);
  EXPECT_EQ(decoded.reason, StartRejectionReason::ALREADY_STARTED);
}

class OrbitalLinkMessageCodecHandoverProspect : public ::testing::TestWithParam<HandoverProspect> {};

TEST_P(OrbitalLinkMessageCodecHandoverProspect, DecodesHandoverProspectViewAsEncoded) {
  // When: An encoded view of the prospect is decoded
  const HandoverProspectView view{PLAYER_A, StepId{7}, GetParam()};
  const HandoverProspectView decoded = decodedByPhone<HandoverProspectView>(encode(view));

  // Then: It is the same view
  EXPECT_EQ(decoded, view);
}

INSTANTIATE_TEST_SUITE_P(EveryProspect,
                         OrbitalLinkMessageCodecHandoverProspect,
                         ::testing::Values(HandoverProspect::NONE,
                                           HandoverProspect::CHOOSE_NOW,
                                           HandoverProspect::SUCCESSOR_READY));

TEST(OrbitalLinkMessageCodec, DecodesFoodViewAsEncoded) {
  // When: An encoded view of two foods is decoded
  const FoodView view{{{FoodId{0}, Point{1, 2}}, {FoodId{3}, Point{12, 8}}}};
  const FoodView decoded = decodedByPhone<FoodView>(encode(view));

  // Then: It is the same view
  EXPECT_EQ(decoded, view);
}

TEST(OrbitalLinkMessageCodec, DecodesEmptyFoodViewAsEncoded) {
  // When: An encoded view without food is decoded
  const FoodView decoded = decodedByPhone<FoodView>(encode(FoodView{}));

  // Then: It has no food either
  EXPECT_EQ(decoded, FoodView{});
}

TEST(OrbitalLinkMessageCodec, DecodesRoundConcludedAsEncoded) {
  // When: The encoded conclusion of a round with a winner is decoded
  const RoundConcluded decoded = decodedByPhone<RoundConcluded>(encode(RoundConcluded{RoundId{3}, Result{PLAYER_B}}));

  // Then: It is the same conclusion
  EXPECT_EQ(decoded.round, RoundId{3});
  EXPECT_EQ(decoded.result, Result{PLAYER_B});
}

TEST(OrbitalLinkMessageCodec, DecodesRoundConcludedWithoutWinnerAsEncoded) {
  // When: The encoded conclusion of a drawn round is decoded
  const RoundConcluded decoded =
      decodedByPhone<RoundConcluded>(encode(RoundConcluded{RoundId{3}, Result{std::nullopt}}));

  // Then: It has no winner either
  EXPECT_EQ(decoded.result, Result{std::nullopt});
}

/// @brief The start with every food id in use is the longest message: the limit leaves room for at least twice its
/// length
TEST(OrbitalLinkMessageCodec, KeepsLongestMessageWellWithinLimit) {
  // When: A game start with a food for every id, in the far corner, is encoded
  FoodView food_view;
  for (int id = 1; id <= food_policy::FOOD_ID_COUNT; ++id) {
    food_view.food.emplace(FoodId{id},
                           Point{board_setup_policy::BOARD.width - 1, board_setup_policy::BOARD.height - 1});
  }
  const std::string text = encode(GameStarted{RoundId{std::numeric_limits<int>::max()},
                                              milliseconds::max(),
                                              HandoverProspectView{PLAYER_A, StepId{0}, HandoverProspect::CHOOSE_NOW},
                                              food_view});

  // Then: Half the limit is enough for it
  EXPECT_LE(text.size(), MAX_TEXT_BYTES / 2);
}

class OrbitalLinkMessageCodecHostToPhone : public ::testing::TestWithParam<UndecodableText> {};

TEST_P(OrbitalLinkMessageCodecHostToPhone, TellsWhyTextIsNoMessage) {
  // When: The text is decoded
  const auto decoded = decodeHostToPhone(GetParam().text);

  // Then: There is no message but the reason
  ASSERT_TRUE(std::holds_alternative<DecodingError>(decoded));
  EXPECT_EQ(std::get<DecodingError>(decoded).reason, GetParam().reason);
}

INSTANTIATE_TEST_SUITE_P(
    UndecodableTexts,
    OrbitalLinkMessageCodecHostToPhone,
    ::testing::Values(
        UndecodableText{"MessageOfAPhone",
                        R"({"type":"start","player":"Player A","round":1})",
                        R"(no message of this direction has the type "start")"},
        UndecodableText{"UnknownEnumValue",
                        R"({"type":"handoverProspectView","player":"Player A","step":7,"prospect":"soon"})",
                        R"(handoverProspectView: "prospect" has the unknown value "soon")"},
        UndecodableText{"ListExpected", R"({"type":"foodView","food":{}})", R"(foodView: "food" is no list)"},
        UndecodableText{"ListItemNoObject", R"({"type":"foodView","food":[3]})", R"(foodView: "id" is missing)"},
        UndecodableText{"FoodIdTwice",
                        R"({"type":"foodView","food":[{"id":3,"position":{"x":1,"y":2}},)"
                        R"({"id":3,"position":{"x":12,"y":8}}]})",
                        R"(foodView: "food" lists an id twice)"},
        UndecodableText{"OmittedInsteadOfNull",
                        R"({"type":"roundConcluded","round":1,"result":{}})",
                        R"(roundConcluded: "winner" is missing)"}),
    nameOf);

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

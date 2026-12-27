// Tests for the JSON phone: the texts it takes from the host and gives to the host and the player's side. Built into
// test_snake and, with Emscripten, as WebAssembly run in Node, so that both builds pass the same tests.

#include <gtest/gtest.h>

#include <chrono>
#include <optional>
#include <string>
#include <vector>

#include "orbital_websocket/json_phone.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using std::chrono::milliseconds;

namespace {

// The host started round 1 at 1000 ms on its game clock, with neither an outlook nor food
const std::string GAME_STARTED =
    R"({"type":"gameStarted","round":1,"t0Ms":1000,"outlook":null,"foodView":{"food":[]}})";

class JsonPhoneTest : public ::testing::Test {
 protected:
  JsonPhoneTest()
      : phone_{PLAYER_A,
               [this](const std::string& text) { to_host_.push_back(text); },
               [this](const std::string& text) { to_player_.push_back(text); }} {}

  // The host started the game; forgets what that reported
  void startGame() {
    phone_.receive(GAME_STARTED);
    to_player_.clear();
  }

  std::vector<std::string> to_host_;    // Texts given to the host, in order
  std::vector<std::string> to_player_;  // Texts given to the player's side, in order
  JsonPhone phone_;
};

}  // namespace

/// @section JsonPhone::start

TEST_F(JsonPhoneTest, SendsStartToHost) {
  // When: the player starts round 1
  phone_.start(RoundId{1});

  // Then: the host gets the start, and the player's side nothing
  EXPECT_EQ(to_host_, (std::vector<std::string>{R"({"type":"start","player":"Player A","round":1})"}));
  EXPECT_TRUE(to_player_.empty());
}

/// @section JsonPhone::receive

TEST_F(JsonPhoneTest, ReportsStartedGame) {
  // When: the host's start arrives
  std::optional<DecodingError> error = phone_.receive(GAME_STARTED);

  // Then: it is taken, and the player's side gets the selection view and the food view
  EXPECT_FALSE(error.has_value());
  EXPECT_EQ(
      to_player_,
      (std::vector<std::string>{
          R"({"type":"selectionView","player":"Player A","selection":null,"step":0,"opportunityOfSubmission":1,"stepIntervalMs":200})",
          R"({"type":"foodView","food":[]})"}));
}

TEST_F(JsonPhoneTest, ReportsHostMessagesOfStartedGame) {
  // Given: the game started
  startGame();

  // When: the host tells an outlook, a food view and the conclusion
  phone_.receive(R"({"type":"handoverOutlookView","player":"Player A","step":7,"outlook":"chooseNow"})");
  phone_.receive(R"({"type":"foodView","food":[{"id":3,"position":{"x":12,"y":8}}]})");
  phone_.receive(R"({"type":"roundConcluded","round":1,"result":{"winner":"Player B"}})");

  // Then: the player's side gets each in the codec's text, in order
  EXPECT_EQ(
      to_player_,
      (std::vector<std::string>{R"({"type":"handoverOutlookView","player":"Player A","step":7,"outlook":"chooseNow"})",
                                R"({"type":"foodView","food":[{"id":3,"position":{"x":12,"y":8}}]})",
                                R"({"type":"roundConcluded","round":1,"result":{"winner":"Player B"}})"}));
}

TEST_F(JsonPhoneTest, ReportsRejectedStart) {
  // When: the host rejects the player's start
  phone_.receive(R"({"type":"startRejected","player":"Player A","reason":"alreadyStarted"})");

  // Then: the player's side gets the rejection
  EXPECT_EQ(to_player_,
            (std::vector<std::string>{R"({"type":"startRejected","player":"Player A","reason":"alreadyStarted"})"}));
}

/// @brief A text that is no message changes nothing, so the phone decides what becomes of its link
TEST_F(JsonPhoneTest, RefusesTextThatIsNoMessageOfHost) {
  // When: a start of the phone's own direction arrives
  std::optional<DecodingError> error = phone_.receive(R"({"type":"start","player":"Player A","round":1})");

  // Then: the phone says why, and reports nothing
  ASSERT_TRUE(error.has_value());
  EXPECT_EQ(error->reason, R"(no message of this direction has the type "start")");
  EXPECT_TRUE(to_player_.empty());
}

/// @section JsonPhone::submit

TEST_F(JsonPhoneTest, ReportsRejectedSubmission) {
  // When: the player submits before the game started
  phone_.submit(Point{3, 4}, milliseconds{0});

  // Then: the player's side gets the rejection, and the host nothing
  EXPECT_EQ(to_player_,
            (std::vector<std::string>{R"({"type":"submissionRejected","player":"Player A","reason":"notStarted"})"}));
  EXPECT_TRUE(to_host_.empty());
}

TEST_F(JsonPhoneTest, ReportsAndSendsAcceptedSubmission) {
  // Given: the game started
  startGame();

  // When: the player submits in step 0
  phone_.submit(Point{12, 8}, milliseconds{1150});

  // Then: the player's side gets the outcome, the record and the new selection view; the host gets the record
  EXPECT_EQ(
      to_player_,
      (std::vector<std::string>{
          R"({"type":"submissionAccepted","player":"Player A","order":1,"submittedAt":0})",
          R"({"type":"orderSubmitted","round":1,"order":1,"player":"Player A","target":{"x":12,"y":8},"submittedAt":0,"replaced":null})",
          R"({"type":"selectionView","player":"Player A","selection":{"order":{"round":1,"id":1,"player":"Player A","target":{"x":12,"y":8}},"submittedAt":0,"replaced":null},"step":0,"opportunityOfSubmission":1,"stepIntervalMs":200})"}));
  EXPECT_EQ(
      to_host_,
      (std::vector<std::string>{
          R"({"type":"orderSubmitted","round":1,"order":1,"player":"Player A","target":{"x":12,"y":8},"submittedAt":0,"replaced":null})"}));
}

/// @section JsonPhone::transmitAtDueOpportunities

TEST_F(JsonPhoneTest, ReportsAndSendsTransmission) {
  // Given: the player selected an order in step 0
  startGame();
  phone_.submit(Point{12, 8}, milliseconds{1000});
  to_player_.clear();
  to_host_.clear();

  // When: the time of the opportunity in step 1 comes
  phone_.transmitAtDueOpportunities(milliseconds{1200});

  // Then: the player's side gets the record and the emptied selection view; the host gets the record
  EXPECT_EQ(
      to_player_,
      (std::vector<std::string>{
          R"({"type":"orderTransmitted","round":1,"order":1,"player":"Player A","target":{"x":12,"y":8},"submittedAt":0,"transmittedAt":1,"replaced":null})",
          R"({"type":"selectionView","player":"Player A","selection":null,"step":1,"opportunityOfSubmission":21,"stepIntervalMs":200})"}));
  EXPECT_EQ(
      to_host_,
      (std::vector<std::string>{
          R"({"type":"orderTransmitted","round":1,"order":1,"player":"Player A","target":{"x":12,"y":8},"submittedAt":0,"transmittedAt":1,"replaced":null})"}));
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

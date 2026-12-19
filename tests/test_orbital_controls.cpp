// Tests for the Orbital Controls: keyboard input of the Orbital Orders terminal shell.

#include <gtest/gtest.h>

#include <optional>
#include <variant>

#include "snake/orbital_controls.hpp"

namespace snake {

namespace {

using orbital::FoodId;
using orbital::game_boundary::FoodView;
using orbital::game_boundary::Submit;
using orbital_controls::Intent;
using orbital_controls::PerPlayerFoodViews;

// A food view per player that differs in where food 3 lies; no food holds any id but 0, 3 and 6
PerPlayerFoodViews makePerPlayerFoodViews() {
  return PerPlayerFoodViews{
      {PLAYER_A, FoodView{{{FoodId{0}, Point{1, 1}}, {FoodId{3}, Point{4, 2}}, {FoodId{6}, Point{9, 9}}}}},
      {PLAYER_B, FoodView{{{FoodId{0}, Point{1, 1}}, {FoodId{3}, Point{8, 7}}, {FoodId{6}, Point{9, 9}}}}}};
}

}  // namespace

/// @section orbital_controls::positionOf

TEST(OrbitalControls, LooksUpPositionOfFoodHoldingId) {
  // When: an id a food holds in the view is looked up
  const std::optional<Point> position =
      orbital_controls::positionOf(FoodView{{{FoodId{0}, Point{3, 4}}, {FoodId{3}, Point{20, 2}}}}, FoodId{3});

  // Then: that food's position results
  EXPECT_EQ(position, (Point{20, 2}));
}

/// @brief An id that rests, or that no food took yet, names no food, so a lookup finds none rather than another food
TEST(OrbitalControls, LooksUpNoPositionOfIdNoFoodHolds) {
  // When: an id no food holds in the view is looked up
  const std::optional<Point> position = orbital_controls::positionOf(FoodView{{{FoodId{0}, Point{3, 4}}}}, FoodId{3});

  // Then: no position results
  EXPECT_EQ(position, std::nullopt);
}

/// @section orbital_controls::interpretKey
/// @subsection food ids

struct FoodIdKeyCase {
  Key key;
  PlayerId player;
  Point target;
};

class OrbitalControlsFoodIdKey : public ::testing::TestWithParam<FoodIdKeyCase> {};

TEST_P(OrbitalControlsFoodIdKey, SubmitsPositionOfFoodInOwnView) {
  // When: a key standing for the id of a food is pressed
  const std::optional<Intent> intent = orbital_controls::interpretKey(makePerPlayerFoodViews(), GetParam().key);

  // Then: the key's player submits the position that food has in their view
  ASSERT_TRUE(intent.has_value());
  const Submit& submit = std::get<Submit>(*intent);
  EXPECT_EQ(submit.player, GetParam().player);
  EXPECT_EQ(submit.target, GetParam().target);
}

INSTANTIATE_TEST_SUITE_P(OrbitalControls,
                         OrbitalControlsFoodIdKey,
                         ::testing::Values(FoodIdKeyCase{Key{'0'}, PLAYER_A, Point{1, 1}},
                                           FoodIdKeyCase{Key{'3'}, PLAYER_A, Point{4, 2}},
                                           FoodIdKeyCase{Key{'p'}, PLAYER_B, Point{1, 1}},
                                           FoodIdKeyCase{Key{'e'}, PLAYER_B, Point{8, 7}},
                                           FoodIdKeyCase{Key{'y'}, PLAYER_B, Point{9, 9}},
                                           FoodIdKeyCase{Key{'z'}, PLAYER_B, Point{9, 9}}));

/// @brief A player who enters the id of a food just eaten orders nothing, rather than another food
TEST(OrbitalControls, SubmitsNothingForIdNoFoodHolds) {
  // When: A enters an id no food holds
  const std::optional<Intent> intent = orbital_controls::interpretKey(makePerPlayerFoodViews(), Key{'5'});

  // Then: nothing is asked for
  EXPECT_FALSE(intent.has_value());
}

/// @subsection other intents

TEST(OrbitalControls, AsksForNewGame) {
  // When: 'n' is pressed
  const std::optional<Intent> intent = orbital_controls::interpretKey(makePerPlayerFoodViews(), Key{'n'});

  // Then: a new game is asked for
  ASSERT_TRUE(intent.has_value());
  EXPECT_TRUE(std::holds_alternative<orbital_controls::NewGame>(*intent));
}

TEST(OrbitalControls, AsksToQuit) {
  // When: Esc is pressed
  const std::optional<Intent> intent = orbital_controls::interpretKey(makePerPlayerFoodViews(), Key{ESCAPE});

  // Then: quitting is asked for
  ASSERT_TRUE(intent.has_value());
  EXPECT_TRUE(std::holds_alternative<orbital_controls::Quit>(*intent));
}

TEST(OrbitalControls, IgnoresUnboundKey) {
  // When: an unbound key is pressed
  const std::optional<Intent> intent = orbital_controls::interpretKey(makePerPlayerFoodViews(), Key{'x'});

  // Then: nothing is asked for
  EXPECT_FALSE(intent.has_value());
}

}  // namespace snake

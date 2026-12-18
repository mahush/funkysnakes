#include <gtest/gtest.h>

#include <optional>

#include "domain/orbital/game_boundary.hpp"

namespace snake {
namespace orbital {
namespace game_boundary {

/// @section game_boundary::positionOf

TEST(OrbitalGameBoundary, LooksUpPositionOfFoodHoldingId) {
  // When: an id a food holds in the view is looked up
  const std::optional<Point> position =
      positionOf(FoodView{{{FoodId{0}, Point{3, 4}}, {FoodId{3}, Point{20, 2}}}}, FoodId{3});

  // Then: that food's position results
  EXPECT_EQ(position, (Point{20, 2}));
}

/// @brief An id that rests, or that no food took yet, names no food, so a lookup finds none rather than another food
TEST(OrbitalGameBoundary, LooksUpNoPositionOfIdNoFoodHolds) {
  // When: an id no food holds in the view is looked up
  const std::optional<Point> position = positionOf(FoodView{{{FoodId{0}, Point{3, 4}}}}, FoodId{3});

  // Then: no position results
  EXPECT_EQ(position, std::nullopt);
}

}  // namespace game_boundary
}  // namespace orbital
}  // namespace snake

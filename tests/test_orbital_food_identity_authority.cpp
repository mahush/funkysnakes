// Tests for the Orbital Food Identity Authority: which food on the board is known by which id.

#include <gtest/gtest.h>

#include <map>
#include <optional>
#include <vector>

#include "domain/orbital/food_identity_authority.hpp"
#include "domain/orbital/food_policy.hpp"

namespace snake {
namespace orbital {

namespace {

using food_identity_authority::State;

// Food items in row 0 from (0,0), one per column
FoodPositions makeFoodRow(int count) {
  FoodPositions food;
  for (int x = 0; x < count; ++x) {
    food.push_back(Point{x, 0});
  }
  return food;
}

}  // namespace

/// @section food_identity_authority::identifyStartFood

TEST(OrbitalFoodIdentityAuthority, GivesStartFoodLowestIdsInOrder) {
  // When: ids are given to three food items
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}, Point{7, 2}});

  // Then: the first holds 0, the second 1, the third 2
  EXPECT_EQ(food_identity_authority::identifiedFood(state),
            (std::map<FoodId, Point>{{FoodId{0}, Point{4, 4}}, {FoodId{1}, Point{1, 1}}, {FoodId{2}, Point{7, 2}}}));
}

TEST(OrbitalFoodIdentityAuthority, GivesNoIdToStartFoodBeyondIdCount) {
  // When: ids are given to one food item more than there are ids
  State state = food_identity_authority::identifyStartFood(makeFoodRow(food_policy::FOOD_ID_COUNT + 1));

  // Then: the last has none
  EXPECT_EQ(food_identity_authority::idAt(state, Point{food_policy::FOOD_ID_COUNT, 0}), std::nullopt);
}

TEST(OrbitalFoodIdentityAuthority, GivesOneIdToStartFoodListedTwice) {
  // When: ids are given to food listing one position twice
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{4, 4}, Point{7, 2}});

  // Then: the position holds 0 and the next food 1
  EXPECT_EQ(food_identity_authority::identifiedFood(state),
            (std::map<FoodId, Point>{{FoodId{0}, Point{4, 4}}, {FoodId{1}, Point{7, 2}}}));
}

/// @section food_identity_authority::observeStep

TEST(OrbitalFoodIdentityAuthority, FreesIdOfEatenFood) {
  // Given: food at (4,4) holds 0 and food at (1,1) holds 1
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}});

  // When: a step eats the food at (4,4)
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{1}, {Point{4, 4}}, {Point{1, 1}});

  // Then: only the food at (1,1) holds an id
  EXPECT_EQ(food_identity_authority::identifiedFood(stepped), (std::map<FoodId, Point>{{FoodId{1}, Point{1, 1}}}));
}

TEST(OrbitalFoodIdentityAuthority, GivesNewFoodLowestAvailableId) {
  // Given: food at (4,4) holds 0 and food at (1,1) holds 1
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}});

  // When: a step adds food at (7,2)
  State stepped =
      food_identity_authority::observeStep(std::move(state), StepId{1}, {}, {Point{4, 4}, Point{1, 1}, Point{7, 2}});

  // Then: it holds 2
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{7, 2}), FoodId{2});
}

TEST(OrbitalFoodIdentityAuthority, GivesSeveralNewFoodsIdsInListOrder) {
  // Given: food at (4,4) holds 0
  State state = food_identity_authority::identifyStartFood({Point{4, 4}});

  // When: a step adds food at (7,2) and then at (1,1)
  State stepped =
      food_identity_authority::observeStep(std::move(state), StepId{1}, {}, {Point{4, 4}, Point{7, 2}, Point{1, 1}});

  // Then: (7,2) holds 1 and (1,1) holds 2
  EXPECT_EQ(food_identity_authority::identifiedFood(stepped),
            (std::map<FoodId, Point>{{FoodId{0}, Point{4, 4}}, {FoodId{1}, Point{7, 2}}, {FoodId{2}, Point{1, 1}}}));
}

/// @brief A stale view naming the id must never point at food that took it over right after
TEST(OrbitalFoodIdentityAuthority, GivesEatenFoodsIdToNoFoodDuringReuseGap) {
  // Given: food at (4,4) holding 0 was eaten in step 1
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}});
  state = food_identity_authority::observeStep(std::move(state), StepId{1}, {Point{4, 4}}, {Point{1, 1}});

  // When: step 2 adds food at (7,2)
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{2}, {}, {Point{1, 1}, Point{7, 2}});

  // Then: it holds 2, not the resting 0
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{7, 2}), FoodId{2});
}

TEST(OrbitalFoodIdentityAuthority, GivesEatenFoodsIdAgainOnceReuseGapPassed) {
  // Given: food at (4,4) holding 0 was eaten in step 1
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}});
  state = food_identity_authority::observeStep(std::move(state), StepId{1}, {Point{4, 4}}, {Point{1, 1}});

  // When: step 3, the reuse gap later, adds food at (7,2)
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{3}, {}, {Point{1, 1}, Point{7, 2}});

  // Then: it holds 0
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{7, 2}), FoodId{0});
}

TEST(OrbitalFoodIdentityAuthority, GivesLowestOfSeveralFreedIds) {
  // Given: food holding 2 and then food holding 0 were eaten in step 1
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}, Point{7, 2}});
  state = food_identity_authority::observeStep(std::move(state), StepId{1}, {Point{7, 2}, Point{4, 4}}, {Point{1, 1}});

  // When: step 3 adds food at (3,3)
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{3}, {}, {Point{1, 1}, Point{3, 3}});

  // Then: it holds 0
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{3, 3}), FoodId{0});
}

/// @brief Steps are taken as given: one observed later than the next ends every rest due by then
TEST(OrbitalFoodIdentityAuthority, EndsRestAtFirstObservedStepAtOrAfterItsEnd) {
  // Given: food at (4,4) holding 0 was eaten in step 1
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}});
  state = food_identity_authority::observeStep(std::move(state), StepId{1}, {Point{4, 4}}, {Point{1, 1}});

  // When: step 5 is observed next and adds food at (7,2)
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{5}, {}, {Point{1, 1}, Point{7, 2}});

  // Then: it holds 0
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{7, 2}), FoodId{0});
}

/// @brief Steps are taken as given, not checked against earlier ones
TEST(OrbitalFoodIdentityAuthority, EndsNoRestWhenEarlierStepIsObserved) {
  // Given: food at (4,4) holding 0 was eaten in step 5
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}});
  state = food_identity_authority::observeStep(std::move(state), StepId{5}, {Point{4, 4}}, {Point{1, 1}});

  // When: step 3 is observed next and adds food at (7,2)
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{3}, {}, {Point{1, 1}, Point{7, 2}});

  // Then: it holds 2, not the resting 0
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{7, 2}), FoodId{2});
}

TEST(OrbitalFoodIdentityAuthority, GivesNoIdToNewFoodBeyondAvailableIds) {
  // Given: as many food items as there are ids hold every id
  FoodPositions food = makeFoodRow(food_policy::FOOD_ID_COUNT);
  State state = food_identity_authority::identifyStartFood(food);

  // When: a step adds food at (5,5)
  food.push_back(Point{5, 5});
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{1}, {}, food);

  // Then: it has none
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{5, 5}), std::nullopt);
}

TEST(OrbitalFoodIdentityAuthority, GivesFoodWithoutIdAnIdOnceOneIsAvailable) {
  // Given: of one food item more than there are ids, the one at (0,0), holding 0, was eaten in step 1; the last has
  // none
  State state = food_identity_authority::identifyStartFood(makeFoodRow(food_policy::FOOD_ID_COUNT + 1));
  FoodPositions food = makeFoodRow(food_policy::FOOD_ID_COUNT + 1);
  food.erase(food.begin());
  state = food_identity_authority::observeStep(std::move(state), StepId{1}, {Point{0, 0}}, food);

  // When: step 3 changes no food
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{3}, {}, food);

  // Then: the last food holds 0
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{food_policy::FOOD_ID_COUNT, 0}), FoodId{0});
}

TEST(OrbitalFoodIdentityAuthority, FreesNothingWhenEatenFoodHasNoId) {
  // Given: of one food item more than there are ids, the last has none
  State state = food_identity_authority::identifyStartFood(makeFoodRow(food_policy::FOOD_ID_COUNT + 1));
  std::map<FoodId, Point> before = food_identity_authority::identifiedFood(state);

  // When: a step eats the last food
  State stepped = food_identity_authority::observeStep(
      std::move(state), StepId{1}, {Point{food_policy::FOOD_ID_COUNT, 0}}, makeFoodRow(food_policy::FOOD_ID_COUNT));

  // Then: every id is held as before
  EXPECT_EQ(food_identity_authority::identifiedFood(stepped), before);
}

/// @brief Outside the admitted input: food leaves the board only by being eaten, and only eating frees an id
TEST(OrbitalFoodIdentityAuthority, KeepsIdOfFoodMissingWithoutBeingEaten) {
  // Given: food at (4,4) holds 0 and food at (1,1) holds 1
  State state = food_identity_authority::identifyStartFood({Point{4, 4}, Point{1, 1}});

  // When: a step eats nothing, but the food after it lacks (4,4)
  State stepped = food_identity_authority::observeStep(std::move(state), StepId{1}, {}, {Point{1, 1}});

  // Then: (4,4) still holds 0
  EXPECT_EQ(food_identity_authority::idAt(stepped, Point{4, 4}), FoodId{0});
}

/// @section food_identity_authority::idAt

TEST(OrbitalFoodIdentityAuthority, GivesNoIdAtPositionWithoutFood) {
  // Given: ids were given to food at (4,4)
  State state = food_identity_authority::identifyStartFood({Point{4, 4}});

  // When: the id at (1,1) is asked for
  std::optional<FoodId> id = food_identity_authority::idAt(state, Point{1, 1});

  // Then: there is none
  EXPECT_EQ(id, std::nullopt);
}

}  // namespace orbital
}  // namespace snake

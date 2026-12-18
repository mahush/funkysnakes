#include "domain/orbital/food_identity_authority.hpp"

#include <iterator>
#include <tuple>

#include "domain/orbital/food_policy.hpp"
#include "snake/container_utils.hpp"

namespace snake {
namespace orbital {
namespace food_identity_authority {

namespace {

using IdentifiedFood = std::map<FoodId, Point>;
using RestingUntil = std::map<FoodId, StepId>;

// An id is available while no food holds it and it does not rest
bool isAvailable(FoodId id, const IdentifiedFood& identified, const RestingUntil& resting_until) {
  return identified.count(id) == 0 && resting_until.count(id) == 0;
}

std::optional<FoodId> lowestAvailableId(const IdentifiedFood& identified, const RestingUntil& resting_until) {
  for (int value = 0; value < food_policy::FOOD_ID_COUNT; ++value) {
    if (isAvailable(FoodId{value}, identified, resting_until)) {
      return FoodId{value};
    }
  }
  return std::nullopt;
}

// Food without an id takes the lowest available one, in list order, as long as ids are available
IdentifiedFood identifyUnidentifiedFood(IdentifiedFood identified,
                                        const RestingUntil& resting_until,
                                        const FoodPositions& food) {
  for (Point position : food) {
    if (containers::keyOf(identified, position)) {
      continue;
    }
    std::optional<FoodId> id = lowestAvailableId(identified, resting_until);
    if (!id) {
      break;
    }
    identified.emplace(*id, position);
  }
  return identified;
}

// An id stops resting once the step its rest ends at has come
RestingUntil endRestsDue(RestingUntil resting_until, StepId step) {
  for (auto it = resting_until.begin(); it != resting_until.end();) {
    it = it->second <= step ? resting_until.erase(it) : std::next(it);
  }
  return resting_until;
}

// The ids of food eaten in the step are freed and rest until the reuse gap after it
std::tuple<IdentifiedFood, RestingUntil> freeIdsOfEatenFood(IdentifiedFood identified,
                                                            RestingUntil resting_until,
                                                            StepId step,
                                                            const std::vector<Point>& eaten) {
  for (Point position : eaten) {
    if (std::optional<FoodId> id = containers::keyOf(identified, position)) {
      identified.erase(*id);
      resting_until[*id] = StepId{step.value + food_policy::FOOD_ID_REUSE_GAP};
    }
  }
  return {std::move(identified), std::move(resting_until)};
}

}  // namespace

State identifyStartFood(const FoodPositions& food) {
  State state;
  state.identified_ = identifyUnidentifiedFood({}, {}, food);
  return state;
}

State observeStep(State state, StepId step, const std::vector<Point>& eaten, const FoodPositions& food) {
  state.resting_until_ = endRestsDue(std::move(state.resting_until_), step);
  std::tie(state.identified_, state.resting_until_) =
      freeIdsOfEatenFood(std::move(state.identified_), std::move(state.resting_until_), step, eaten);
  state.identified_ = identifyUnidentifiedFood(std::move(state.identified_), state.resting_until_, food);
  return state;
}

std::optional<FoodId> idAt(const State& state, Point position) {
  return containers::keyOf(state.identified_, position);
}

std::map<FoodId, Point> identifiedFood(const State& state) { return state.identified_; }

}  // namespace food_identity_authority
}  // namespace orbital
}  // namespace snake

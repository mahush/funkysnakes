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
using BlockedUntil = std::map<FoodId, StepId>;

// An id is available while no food holds it and it is not blocked
bool isAvailable(FoodId id, const IdentifiedFood& identified, const BlockedUntil& blocked_until) {
  return identified.count(id) == 0 && blocked_until.count(id) == 0;
}

std::optional<FoodId> lowestAvailableId(const IdentifiedFood& identified, const BlockedUntil& blocked_until) {
  for (int value = 0; value < food_policy::FOOD_ID_COUNT; ++value) {
    if (isAvailable(FoodId{value}, identified, blocked_until)) {
      return FoodId{value};
    }
  }
  return std::nullopt;
}

// Food without an id takes the lowest available one, in list order, as long as ids are available
IdentifiedFood identifyUnidentifiedFood(IdentifiedFood identified,
                                        const BlockedUntil& blocked_until,
                                        const FoodPositions& food) {
  for (Point position : food) {
    if (containers::keyOf(identified, position)) {
      continue;
    }
    std::optional<FoodId> id = lowestAvailableId(identified, blocked_until);
    if (!id) {
      break;
    }
    identified.emplace(*id, position);
  }
  return identified;
}

// An id is no longer blocked once the step it is blocked until has come
BlockedUntil unblockIdsDue(BlockedUntil blocked_until, StepId step) {
  for (auto it = blocked_until.begin(); it != blocked_until.end();) {
    it = it->second <= step ? blocked_until.erase(it) : std::next(it);
  }
  return blocked_until;
}

// The ids of food eaten in the step are freed and blocked until the reuse gap after it
std::tuple<IdentifiedFood, BlockedUntil> freeIdsOfEatenFood(IdentifiedFood identified,
                                                            BlockedUntil blocked_until,
                                                            StepId step,
                                                            const std::vector<Point>& eaten) {
  for (const Point position : eaten) {
    if (std::optional<FoodId> id = containers::keyOf(identified, position)) {
      identified.erase(*id);
      blocked_until[*id] = StepId{step.value + food_policy::FOOD_ID_REUSE_GAP};
    }
  }
  return {std::move(identified), std::move(blocked_until)};
}

}  // namespace

State identifyStartFood(const FoodPositions& food) {
  State state;
  state.position_by_id_ = identifyUnidentifiedFood({}, {}, food);
  return state;
}

State observeStep(State state, StepId step, const std::vector<Point>& eaten, const FoodPositions& food) {
  state.blocked_until_ = unblockIdsDue(std::move(state.blocked_until_), step);
  std::tie(state.position_by_id_, state.blocked_until_) =
      freeIdsOfEatenFood(std::move(state.position_by_id_), std::move(state.blocked_until_), step, eaten);
  state.position_by_id_ = identifyUnidentifiedFood(std::move(state.position_by_id_), state.blocked_until_, food);
  return state;
}

std::optional<FoodId> idAt(const State& state, Point position) {
  return containers::keyOf(state.position_by_id_, position);
}

std::map<FoodId, Point> identifiedFood(const State& state) { return state.position_by_id_; }

}  // namespace food_identity_authority
}  // namespace orbital
}  // namespace snake

#include "domain/orbital/game_boundary.hpp"

#include "snake/container_utils.hpp"

namespace snake {
namespace orbital {
namespace game_boundary {

std::optional<Point> positionOf(const FoodView& view, FoodId id) { return containers::valueAt(view.food, id); }

}  // namespace game_boundary
}  // namespace orbital
}  // namespace snake

#include "snake/orbital_controls.hpp"

#include <string_view>
#include <tuple>

#include "snake/container_utils.hpp"

namespace snake {
namespace orbital_controls {

namespace {

using orbital::FoodId;
using orbital::game_boundary::FoodView;
using orbital::game_boundary::Submit;

// The digit row and the letters below it; a key's index is the id it enters
constexpr std::string_view DIGIT_KEYS = "0123456789";
constexpr std::string_view LETTER_KEYS = "pqwertyuio";

// Player and food id a key enters
std::optional<std::tuple<PlayerId, FoodId>> tryFoodIdEntry(char key) {
  if (const auto digit = DIGIT_KEYS.find(key); digit != std::string_view::npos) {
    return std::make_tuple(PlayerId{PLAYER_A}, FoodId{static_cast<int>(digit)});
  }
  const char letter = key == 'z' ? 'y' : key;
  if (const auto digit = LETTER_KEYS.find(letter); digit != std::string_view::npos) {
    return std::make_tuple(PlayerId{PLAYER_B}, FoodId{static_cast<int>(digit)});
  }
  return std::nullopt;
}

}  // namespace

std::optional<Point> positionOf(const FoodView& view, FoodId id) { return containers::valueAt(view.food, id); }

std::optional<Intent> interpretKey(const PerPlayerFoodViews& per_player_food_views, const Key& key) {
  const char* character = std::get_if<char>(&key);
  if (character == nullptr) {
    return std::nullopt;
  }
  if (const auto entry = tryFoodIdEntry(*character)) {
    const auto& [player, food_id] = *entry;
    const std::optional<Point> target = positionOf(per_player_food_views.at(player), food_id);
    return target ? std::optional<Intent>{Submit{player, *target}} : std::nullopt;
  }
  switch (*character) {
    case 'n':
      return NewGame{};
    case ESCAPE:
      return Quit{};
    default:
      return std::nullopt;
  }
}

}  // namespace orbital_controls
}  // namespace snake

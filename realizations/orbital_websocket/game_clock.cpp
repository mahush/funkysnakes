#include "orbital_websocket/game_clock.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using std::chrono::milliseconds;

GameClock::GameClock(RealTime origin) : origin_{origin} {}

milliseconds GameClock::at(RealTime real_time) const { return std::chrono::floor<milliseconds>(real_time - origin_); }

GameClock::RealTime GameClock::realTimeOf(milliseconds game_time) const { return origin_ + game_time; }

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

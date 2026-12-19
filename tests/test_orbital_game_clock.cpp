#include <gtest/gtest.h>

#include <chrono>

#include "orbital_websocket/game_clock.hpp"

namespace snake {
namespace orbital {
namespace websocket {

using std::chrono::microseconds;
using std::chrono::milliseconds;

namespace {

constexpr GameClock::RealTime ORIGIN{std::chrono::hours{5}};

}  // namespace

/// @section GameClock::at

TEST(GameClock, ReadsTimeSinceItsOrigin) {
  // When: the clock is read at its origin and later
  const GameClock clock{ORIGIN};
  const milliseconds at_origin = clock.at(ORIGIN);
  const milliseconds later = clock.at(ORIGIN + milliseconds{1234});

  // Then: it reads the time that passed since the origin
  EXPECT_EQ(at_origin, milliseconds{0});
  EXPECT_EQ(later, milliseconds{1234});
}

TEST(GameClock, ReadsLatestWholeMillisecondReached) {
  // When: the clock is read within a millisecond, after and before its origin
  const GameClock clock{ORIGIN};
  const milliseconds after_origin = clock.at(ORIGIN + microseconds{200999});
  const milliseconds before_origin = clock.at(ORIGIN - microseconds{1});

  // Then: it reads the millisecond already reached, on either side of the origin
  EXPECT_EQ(after_origin, milliseconds{200});
  EXPECT_EQ(before_origin, milliseconds{-1});
}

/// @section GameClock::realTimeOf

/// @brief A timer set to this real time fires neither before the game time nor later than needed
TEST(GameClock, GivesEarliestRealTimeThatReadsAsGameTime) {
  // When: the real time of a game time is asked for
  const GameClock clock{ORIGIN};
  const GameClock::RealTime real_time = clock.realTimeOf(milliseconds{600});

  // Then: the clock reads the game time from then on, and less just before
  EXPECT_EQ(clock.at(real_time), milliseconds{600});
  EXPECT_EQ(clock.at(real_time - GameClock::RealTime::duration{1}), milliseconds{599});
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

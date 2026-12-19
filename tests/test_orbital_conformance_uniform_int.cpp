// Tests for the uniform integers of the conformance runs: a seed yields pinned integers, alike with every standard
// library.

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>
#include <random>
#include <stdexcept>
#include <vector>

#include "orbital_conformance/uniform_int.hpp"

namespace snake {
namespace orbital {
namespace conformance {

/// @section uniformInt

/// @brief The first output of a default-seeded std::mt19937 is 3499211612 with every standard library; the integer
/// mapped from it is pinned, so a standard library that maps it otherwise fails here
TEST(OrbitalConformanceUniformInt, MapsOutputIntoRangeByFixedFormula) {
  // When: an integer in [-3, 3] is taken from a default-seeded engine
  std::mt19937 engine;
  std::int64_t integer = uniformInt(engine, -3, 3);

  // Then: 3499211612 * 7 >> 32 is offset 5 from min
  EXPECT_EQ(integer, 2);
}

TEST(OrbitalConformanceUniformInt, YieldsPinnedIntegersOfSeed) {
  // When: eight integers in [1, 6] are taken from an engine seeded with 7
  std::mt19937 engine{7};
  std::vector<std::int64_t> integers;
  for (int count = 0; count < 8; ++count) {
    integers.push_back(uniformInt(engine, 1, 6));
  }

  // Then: they are the pinned ones
  EXPECT_EQ(integers, (std::vector<std::int64_t>{1, 2, 5, 2, 3, 6, 5, 3}));
}

TEST(OrbitalConformanceUniformInt, YieldsOutputItselfOverFullRange) {
  // When: an integer in [0, 2^32 - 1] is taken from a default-seeded engine
  std::mt19937 engine;
  std::int64_t integer = uniformInt(engine, 0, 4294967295);

  // Then: it is the first output
  EXPECT_EQ(integer, 3499211612);
}

/// @brief For [0, 2^31] the threshold is 2^31 - 1: the default-seeded engine's second output 581869302 maps to lower
/// bits below it and is rejected, so the integer comes from the third output 3890346734
TEST(OrbitalConformanceUniformInt, RejectsOutputsThatWouldFavorSomeIntegers) {
  // Given: a default-seeded engine past its first output
  std::mt19937 engine;
  engine.discard(1);

  // When: an integer in [0, 2^31] is taken
  std::int64_t integer = uniformInt(engine, 0, 2147483648);

  // Then: it comes from the third output, and the engine continues with the fourth
  EXPECT_EQ(integer, 1945173367);
  EXPECT_EQ(engine(), 3586334585U);
}

TEST(OrbitalConformanceUniformInt, RejectsMaxBelowMin) {
  // When/Then: a range from 1 to 0 is refused
  std::mt19937 engine;
  EXPECT_THROW(uniformInt(engine, 1, 0), std::invalid_argument);
}

TEST(OrbitalConformanceUniformInt, RejectsRangeBeyondEngineOutputs) {
  // When/Then: a range of 2^32 + 1 integers is refused
  std::mt19937 engine;
  EXPECT_THROW(uniformInt(engine, 0, 4294967296), std::invalid_argument);
}

/// @brief The difference of these endpoints overflows std::int64_t; the range is refused all the same
TEST(OrbitalConformanceUniformInt, RejectsRangeBeyondEngineOutputsAtExtremeEndpoints) {
  // When/Then: a range from the least std::int64_t to 0 is refused
  std::mt19937 engine;
  EXPECT_THROW(uniformInt(engine, std::numeric_limits<std::int64_t>::min(), 0), std::invalid_argument);
}

}  // namespace conformance
}  // namespace orbital
}  // namespace snake

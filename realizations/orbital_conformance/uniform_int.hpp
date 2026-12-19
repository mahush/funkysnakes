#pragma once

#include <cstdint>
#include <random>

namespace snake {
namespace orbital {
namespace conformance {

/**
 * @brief The next uniform integer in [min, max] from the engine, alike with every standard library
 *
 * std::mt19937 yields the same outputs with every standard library, but std::uniform_int_distribution maps them into a
 * range differently per library. This function maps them by a fixed formula on the 32-bit outputs (Lemire's
 * multiply-and-reject method), so a seed yields the same integers with every standard library.
 *
 * @param engine Engine advanced by one output, or more for outputs rejected to keep the integers uniform
 * @param min Least integer
 * @param max Greatest integer; at most 2^32 - 1 above min
 * @return An integer in [min, max]
 * @throws std::invalid_argument if max is less than min or more than 2^32 - 1 above it
 */
std::int64_t uniformInt(std::mt19937& engine, std::int64_t min, std::int64_t max);

}  // namespace conformance
}  // namespace orbital
}  // namespace snake

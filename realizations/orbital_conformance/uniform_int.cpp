#include "orbital_conformance/uniform_int.hpp"

#include <stdexcept>

namespace snake {
namespace orbital {
namespace conformance {

namespace {

constexpr std::uint64_t ENGINE_OUTPUT_COUNT = std::uint64_t{1} << 32U;
constexpr std::uint64_t LOWER_32_BITS = ENGINE_OUTPUT_COUNT - 1;

std::uint64_t nextOutput(std::mt19937& engine) { return static_cast<std::uint64_t>(engine()) & LOWER_32_BITS; }

}  // namespace

std::int64_t uniformInt(std::mt19937& engine, std::int64_t min, std::int64_t max) {
  if (max < min) {
    throw std::invalid_argument{"a uniform integer needs min <= max"};
  }
  // Unsigned, as the difference of extreme endpoints overflows std::int64_t
  const std::uint64_t greatest_offset = static_cast<std::uint64_t>(max) - static_cast<std::uint64_t>(min);
  if (greatest_offset >= ENGINE_OUTPUT_COUNT) {
    throw std::invalid_argument{"a uniform integer needs at most 2^32 integers in [min, max]"};
  }
  const std::uint64_t integer_count = greatest_offset + 1;
  // An output scaled by the integer count carries the offset from min in its upper 32 bits. Outputs whose lower 32 bits
  // fall below the threshold are rejected, so equally many outputs map to every offset.
  const std::uint64_t threshold = (ENGINE_OUTPUT_COUNT - integer_count) % integer_count;
  std::uint64_t scaled = nextOutput(engine) * integer_count;
  while ((scaled & LOWER_32_BITS) < threshold) {
    scaled = nextOutput(engine) * integer_count;
  }
  return min + static_cast<std::int64_t>(scaled >> 32U);
}

}  // namespace conformance
}  // namespace orbital
}  // namespace snake

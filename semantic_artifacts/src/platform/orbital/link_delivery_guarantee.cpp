#include "platform/orbital/link_delivery_guarantee.hpp"

namespace snake {
namespace orbital {
namespace platform {
namespace link_delivery_guarantee {

bool isKept(std::size_t sent_count, const std::vector<std::size_t>& delivered_positions) {
  for (std::size_t arrival = 0; arrival < delivered_positions.size(); ++arrival) {
    if (arrival >= sent_count || delivered_positions[arrival] != arrival) {
      return false;
    }
  }
  return true;
}

}  // namespace link_delivery_guarantee
}  // namespace platform
}  // namespace orbital
}  // namespace snake

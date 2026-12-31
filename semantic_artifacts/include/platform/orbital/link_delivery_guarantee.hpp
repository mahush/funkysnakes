#pragma once

#include <cstddef>
#include <vector>

namespace snake {
namespace orbital {
namespace platform {
namespace link_delivery_guarantee {

/**
 * Link Delivery Guarantee - every link between the host and a phone delivers each message at most once, in the order it
 * was sent, and none before every message sent earlier
 *
 * Delay is not limited, so the messages sent last may never arrive. Messages of different links arrive in any order. A
 * transport that resends, for instance after a reconnect, does not keep the guarantee by itself.
 *
 * @esa role Platform Guarantee
 */

/**
 * Admitted input: for each message delivered, in order of delivery, its position in the order sent, counting from 0.
 */
bool isKept(std::size_t sent_count, const std::vector<std::size_t>& delivered_positions);

}  // namespace link_delivery_guarantee
}  // namespace platform
}  // namespace orbital
}  // namespace snake

#pragma once

#include <cstddef>
#include <vector>

namespace snake {
namespace orbital {
namespace platform {
namespace link_delivery_guarantee {

/**
 * Link Delivery Guarantee - what every placement link between the host and a phone delivers
 *
 * Platform Guarantee, a required one: each link, from a phone to the host and from the host to a phone, delivers each
 * message at most once, in the order it was sent, and none before every message sent earlier: what has arrived is
 * always the beginning of what was sent. Delay is not limited, so the messages sent last may not have arrived yet, or
 * never arrive. Messages of different links arrive in any order relative to each other.
 *
 * A violation is a defect of the platform, outside what the receivers that rely on the guarantee admit. A transport
 * that resends, for instance after a reconnect, does not keep the guarantee by itself.
 *
 * @esa role Platform Guarantee
 */

/**
 * @brief Whether the deliveries of one link keep the guarantee
 *
 * @param sent How many messages the link was given to send
 * @param delivered For each message delivered, in order of delivery, its position in the order sent, counting from 0
 * @return True if delivered counts 0, 1, 2 and so on, ending before sent
 */
bool isKept(std::size_t sent, const std::vector<std::size_t>& delivered);

}  // namespace link_delivery_guarantee
}  // namespace platform
}  // namespace orbital
}  // namespace snake

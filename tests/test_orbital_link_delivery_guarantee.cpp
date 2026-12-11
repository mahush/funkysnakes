#include <gtest/gtest.h>

#include "platform/orbital/link_delivery_guarantee.hpp"

namespace snake {
namespace orbital {
namespace platform {

using link_delivery_guarantee::isKept;

/// @section link_delivery_guarantee::isKept

TEST(OrbitalLinkDeliveryGuarantee, IsKeptWhenEveryMessageArrivedInOrder) {
  // When: three messages were sent and arrived in the order sent
  const bool kept = isKept(3, {0, 1, 2});

  // Then: the guarantee is kept
  EXPECT_TRUE(kept);
}

/// @brief Delay is not limited, so a message not arrived yet is no violation
TEST(OrbitalLinkDeliveryGuarantee, IsKeptWhileTheMessagesSentLastHaveNotArrived) {
  // When: of three messages sent, only the first arrived
  const bool kept = isKept(3, {0});

  // Then: the guarantee is kept
  EXPECT_TRUE(kept);
}

TEST(OrbitalLinkDeliveryGuarantee, IsKeptWhileNoMessageHasArrived) {
  // When: two messages were sent and none arrived
  const bool kept = isKept(2, {});

  // Then: the guarantee is kept
  EXPECT_TRUE(kept);
}

TEST(OrbitalLinkDeliveryGuarantee, IsBrokenByMessageArrivingTwice) {
  // When: the first of two messages arrived twice
  const bool kept = isKept(2, {0, 0, 1});

  // Then: the guarantee is broken
  EXPECT_FALSE(kept);
}

TEST(OrbitalLinkDeliveryGuarantee, IsBrokenByMessagesArrivingOutOfOrder) {
  // When: the second message arrived before the first
  const bool kept = isKept(2, {1, 0});

  // Then: the guarantee is broken
  EXPECT_FALSE(kept);
}

/// @brief What has arrived is the beginning of what was sent: a later message never arrives in place of a lost one
TEST(OrbitalLinkDeliveryGuarantee, IsBrokenByMessageArrivingBeforeAnEarlierOne) {
  // When: of three messages, the first and the third arrived
  const bool kept = isKept(3, {0, 2});

  // Then: the guarantee is broken
  EXPECT_FALSE(kept);
}

TEST(OrbitalLinkDeliveryGuarantee, IsBrokenByMessageThatWasNeverSent) {
  // When: two messages arrived of one sent
  const bool kept = isKept(1, {0, 1});

  // Then: the guarantee is broken
  EXPECT_FALSE(kept);
}

}  // namespace platform
}  // namespace orbital
}  // namespace snake

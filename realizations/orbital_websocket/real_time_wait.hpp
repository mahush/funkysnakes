#pragma once

#include <chrono>
#include <functional>
#include <thread>

namespace snake {
namespace orbital {
namespace websocket {

/**
 * @brief How long to wait for what is to come, far longer than it takes
 */
constexpr std::chrono::seconds DEADLINE{10};

/**
 * @brief Wait until a condition holds, up to the deadline
 *
 * @return Whether it held by the deadline
 */
inline bool comesTrue(const std::function<bool()>& condition_fn) {
  const auto deadline = std::chrono::steady_clock::now() + DEADLINE;
  while (!condition_fn()) {
    if (std::chrono::steady_clock::now() > deadline) {
      return false;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds{2});
  }
  return true;
}

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

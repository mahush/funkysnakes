#pragma once

#include <chrono>
#include <optional>
#include <string>
#include <vector>

namespace snake {
namespace orbital {
namespace websocket {

/**
 * @brief A text one end of a link handed over or was handed, and what the game clock read then
 */
struct LoggedText {
  std::string text;
  std::chrono::milliseconds at;
};

/**
 * @brief What happened at one end of a placement link, for diagnosis: nothing the game does depends on it
 */
struct LinkEndLog {
  std::vector<LoggedText> sent;        // In the order this end's placement sent them
  std::vector<LoggedText> received;    // In the order they reached this end's placement
  std::optional<std::string> failure;  // Why the link failed, the first reason; empty while it works
};

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

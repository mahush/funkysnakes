#pragma once

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "domain/common/game_primitives.hpp"
#include "domain/common/players.hpp"
#include "domain/orbital/identities.hpp"
#include "orbital_placements/phone_composition.hpp"
#include "orbital_websocket/link_message_codec.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * JSON phone - a phone composition that takes the host's messages and gives its own facts as JSON text
 *
 * Platform code without meaning, free of clocks, timers and sockets: whoever runs the device supplies the times, on the
 * host's game clock, and carries the texts. It lets a device that is not written in C++, such as a browser page, run
 * the phone composition.
 *
 * - What the composition forwards to the host is the text of its link message.
 * - What the composition reports to the player's side is the text of the codec's phone report or, for a fact the link
 *   carries too, of its link message.
 *
 * Every call gives the texts it caused before it returns, in the order PhoneComposition defines. The callables must not
 * throw, as the callbacks of PhoneComposition must not.
 */
class JsonPhone {
 public:
  using TakeTextFn = std::function<void(const std::string& text)>;

  /**
   * @param player The player this device belongs to; valid UTF-8
   * @param send_to_host_fn Takes each message to the host
   * @param report_to_player_fn Takes each report to the player's side
   */
  JsonPhone(const PlayerId& player, TakeTextFn send_to_host_fn, TakeTextFn report_to_player_fn);
  ~JsonPhone();

  JsonPhone(const JsonPhone&) = delete;
  JsonPhone& operator=(const JsonPhone&) = delete;

  /**
   * @brief Take a message of the host
   *
   * @param text Any text
   * @return Why the text is no message of the host, in which case nothing takes effect; empty if it is one
   */
  std::optional<DecodingError> receive(const std::string& text);

  /**
   * @brief The player starts the game
   *
   * @param round Identity of the round to start
   */
  void start(RoundId round);

  /**
   * @brief Transmit at every opportunity whose time has come, as PhoneComposition does
   *
   * @param host_time The device's reading of the host game clock
   */
  void transmitAtDueOpportunities(std::chrono::milliseconds host_time);

  /**
   * @brief The player submits a target, as PhoneComposition takes it
   *
   * @param target Board position
   * @param host_time The device's reading of the host game clock when the player submitted
   */
  void submit(Point target, std::chrono::milliseconds host_time);

 private:
  class Uplink;
  class PlayersSide;

  const PlayerId player_;
  // Where the composition forwards and reports to
  const std::unique_ptr<Uplink> uplink_;
  const std::unique_ptr<PlayersSide> players_side_;
  placements::PhoneComposition composition_;
};

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

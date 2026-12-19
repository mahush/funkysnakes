#pragma once

#include <string>
#include <variant>

#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/order.hpp"

namespace snake {
namespace orbital {
namespace websocket {

/**
 * Link message codec - the messages of a placement link as JSON text
 *
 * Platform code without meaning. Each message is one JSON object. Its `type` names the C++ type of the fact it carries,
 * and its other fields are that type's, both in camelCase:
 *
 *   {"type":"start","player":"Player A","round":1}
 *   {"type":"orderSubmitted","round":1,"order":2,"player":"Player A","target":{"x":12,"y":8},"submittedAt":7,
 *    "replaced":null}
 *   {"type":"orderTransmitted","round":1,"order":2,"player":"Player A","target":{"x":12,"y":8},"submittedAt":7,
 *    "transmittedAt":10,"replaced":1}
 *
 * An identity is its number, and an empty optional is null, so every field is always present. Which phone a message
 * comes from or goes to is not part of it: that is known from the link it travels on.
 *
 * Text is decoded only if it is a message of the link's direction with every field present, of its type and in its
 * range; further fields are ignored. What becomes of a link that delivered anything else is the receiver's to handle: a
 * receiver that skips the message and goes on breaks the Link Delivery Guarantee.
 */

/**
 * @brief A fact a phone sends to the host
 */
using PhoneToHostMessage = std::variant<game_boundary::Start, OrderSubmitted, OrderTransmitted>;

/**
 * @brief Why a text could not be decoded
 */
struct DecodingError {
  std::string reason;
};

/**
 * @brief Encode a message as JSON text
 *
 * @param message The message; its player is valid UTF-8
 * @return The text, on one line
 */
std::string encode(const PhoneToHostMessage& message);

/**
 * @brief Decode a message a phone sent to the host
 *
 * @param text Any text
 * @return The message, or why the text is none
 */
std::variant<PhoneToHostMessage, DecodingError> decodePhoneToHost(const std::string& text);

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

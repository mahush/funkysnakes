#pragma once

#include <cstddef>
#include <string>
#include <variant>

#include "domain/orbital/game_boundary.hpp"
#include "domain/orbital/order.hpp"
#include "domain/orbital/round_authority.hpp"
#include "orbital_placements/placement_link.hpp"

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
 *   {"type":"gameStarted","round":1,"t0Ms":5200,"prospect":{"player":"Player A","step":0,"prospect":"none"},
 *    "foodView":{"food":[{"id":3,"position":{"x":12,"y":8}}]}}
 *   {"type":"startRejected","player":"Player A","reason":"alreadyStarted"}
 *   {"type":"handoverProspectView","player":"Player A","step":7,"prospect":"chooseNow"}
 *   {"type":"foodView","food":[]}
 *   {"type":"roundConcluded","round":1,"result":{"winner":null}}
 *
 * An identity is its number, a time is in milliseconds, an enum value is its name in camelCase, and the food by id is a
 * list. An empty optional is null, so every field is always present. Which phone a message comes from or goes to is not
 * part of it: that is known from the link it travels on.
 *
 * Text is decoded only if it is a message of the link's direction with every field present, of its type and in its
 * range, and no food id listed twice; further fields are ignored. What becomes of a link that delivered anything else
 * is the receiver's to handle: a receiver that skips the message and goes on breaks the Link Delivery Guarantee.
 */

/**
 * @brief A fact a phone sends to the host
 */
using PhoneToHostMessage = std::variant<game_boundary::Start, OrderSubmitted, OrderTransmitted>;

/**
 * @brief A fact the host sends to a phone
 */
using HostToPhoneMessage = std::variant<placements::placement_link::GameStarted,
                                        game_boundary::StartRejected,
                                        game_boundary::HandoverProspectView,
                                        game_boundary::FoodView,
                                        round_authority::RoundConcluded>;

/**
 * @brief The longest text a link carries: every message of a game is far shorter, so a longer text is none
 */
constexpr std::size_t MAX_TEXT_BYTES{4096};

/**
 * @brief Why a text could not be decoded
 */
struct DecodingError {
  std::string reason;
};

/**
 * @brief Encode a message as JSON text
 *
 * @param message The message; the players it names are valid UTF-8
 * @return The text, on one line
 */
std::string encode(const PhoneToHostMessage& message);
std::string encode(const HostToPhoneMessage& message);

/**
 * @brief Decode a message a phone sent to the host
 *
 * @param text Any text
 * @return The message, or why the text is none
 */
std::variant<PhoneToHostMessage, DecodingError> decodePhoneToHost(const std::string& text);

/**
 * @brief Decode a message the host sent to a phone
 *
 * @param text Any text
 * @return The message, or why the text is none
 */
std::variant<HostToPhoneMessage, DecodingError> decodeHostToPhone(const std::string& text);

}  // namespace websocket
}  // namespace orbital
}  // namespace snake

// Link message decoding: the fields the page reads of the texts the phone takes and gives, as the link message codec
// writes them (realizations/orbital_websocket/link_message_codec.hpp)
//
// Platform code without meaning. The phone decodes every text in full; the page reads only the few fields it needs, of
// texts the phone already took or gave.

import type { FoodView } from "./food_view.ts";

/**
 * The start of a game, as the host tells a phone
 */
export interface GameStarted {
  readonly round: number;
  readonly t0Ms: number;  // Host game clock when the game started
}

/**
 * @brief The start of a game a text of the host tells
 *
 * @return Nothing for a text that is no start of a game
 */
export function decodeGameStarted(text: string): GameStarted | undefined {
  const message = JSON.parse(text);
  return message.type === "gameStarted" && Number.isInteger(message.round) && Number.isInteger(message.t0Ms)
    ? { round: message.round, t0Ms: message.t0Ms }
    : undefined;
}

/**
 * @brief The food view a text of the phone reports
 *
 * @return Nothing for a text that is no food view
 */
export function decodeFoodView(text: string): FoodView | undefined {
  const report = JSON.parse(text);
  return report.type === "foodView" && Array.isArray(report.food) ? { food: report.food } : undefined;
}

/**
 * A start the host rejected, as the phone reports it to the player who started
 */
export interface StartRejected {
  readonly player: string;
  readonly reason: string;
}

/**
 * @brief The rejected start a text of the phone reports
 *
 * @return Nothing for a text that is no rejected start
 */
export function decodeStartRejected(text: string): StartRejected | undefined {
  const report = JSON.parse(text);
  return report.type === "startRejected" && typeof report.player === "string" && typeof report.reason === "string"
    ? { player: report.player, reason: report.reason }
    : undefined;
}

// Recorded inputs: what the player did on the page, recorded as it happened, close to the shape of the run inputs
// (realizations/orbital_conformance/run_inputs.hpp), so that the game can be replayed in the Domain Application
//
// Platform code without meaning. Each tap's time is the page's reading of the host clock before any phone code runs, so
// the recorded inputs are independent of what the phone makes of the tap (ESA H9); a host's record could not check
// the phone's own submission steps. Beside the run inputs, each tap also carries its food id; the random seed is not in
// them, as the host does not tell it yet, and neither is how long the run lasts (slice 5).

import type { Point } from "./orbital_phone_module.ts";

/**
 * A tap the player made: the food ordered and the position submitted for it
 */
export interface RecordedTap {
  readonly player: string;
  readonly foodId: number;
  readonly target: Point;
  readonly atMs: number;  // Since the start of the game, on the page's reading of the host clock; whole
}

export interface RecordedInputs {
  readonly round: number | null;    // Of the game that started; null before
  readonly starter: string | null;  // The player of this page if a start of it was not rejected; null otherwise
  readonly taps: readonly RecordedTap[];
}

export const NO_INPUTS: RecordedInputs = { round: null, starter: null, taps: [] };

/**
 * @brief The inputs with the player who started
 */
export function recordStart(inputs: RecordedInputs, player: string): RecordedInputs {
  return { ...inputs, starter: player };
}

/**
 * @brief The inputs with the round of the game that started
 */
export function recordRound(inputs: RecordedInputs, round: number): RecordedInputs {
  return { ...inputs, round };
}

/**
 * @brief The inputs with a tap after those before
 */
export function recordTap(inputs: RecordedInputs, tap: RecordedTap): RecordedInputs {
  return { ...inputs, taps: [...inputs.taps, tap] };
}

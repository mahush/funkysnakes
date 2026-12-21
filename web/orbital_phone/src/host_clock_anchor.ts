// Host clock anchor: how the page reads the host's game clock
//
// Platform code. It takes the host's game clock to read t0 when the game's start arrives at the page, so the page reads
// the host's time behind by the one-way delay of that message, a few milliseconds on a LAN. The page does not align its
// reading; the host measures how far it is off with its clock probes and logs it (clock_probe_answer.ts).

/**
 * Where the page's own clock meets the host's game clock
 */
export interface HostClockAnchor {
  readonly t0Ms: number;             // Host game clock when the game started, as the host told
  readonly startArrivedAtMs: number; // Page's own clock when that message arrived
}

/**
 * @brief The page's reading of the host game clock at a time of its own clock
 */
export function hostTimeAt(anchor: HostClockAnchor, localTimeMs: number): number {
  return anchor.t0Ms + (localTimeMs - anchor.startArrivedAtMs);
}

/**
 * What the page's clock reads at a moment
 */
export interface ClockReading {
  readonly ms: number;               // In milliseconds, with a fraction
  readonly readsHostClock: boolean;  // Whether it is a reading of the host game clock; otherwise of the page's own clock
}

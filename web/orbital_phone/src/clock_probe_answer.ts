// Clock probe answer: how the page answers the host's probes of its reading of the host game clock, as the host's clock
// probe defines them (realizations/orbital_websocket/clock_probe.hpp)
//
// Platform code without meaning: nothing the game does depends on it. The page answers each probe at once with its
// clock reading when the probe arrived and when it answered; the host measures from them how far the page's reading is
// off, and logs it. The page computes nothing and logs nothing of it.

import type { ClockReading } from "./host_clock_anchor.ts";

/**
 * @brief The answer to a text of the host's clock probe
 *
 * @param text Any text the host sent on the clock connection
 * @param readClock Reads the page's clock; called first, as the probe's arrival, and last, as the answer
 * @return The answer's text, or nothing for a text that is no probe
 */
export function answerClockProbe(text: string, readClock: () => ClockReading): string | undefined {
  const received = readClock();
  let probe: unknown;
  try {
    probe = JSON.parse(text);
  } catch {
    return undefined;
  }
  if (!isProbe(probe)) {
    return undefined;
  }
  const answered = readClock();
  return JSON.stringify({
    type: "clockProbeAnswer",
    probedAtMs: probe.probedAtMs,
    receivedAtMs: received.ms,
    answeredAtMs: answered.ms,
    // A probe is answered within one call, which no start can arrive in, so both readings are of the same clock
    readsHostClock: answered.readsHostClock,
  });
}

function isProbe(value: unknown): value is { type: "clockProbe"; probedAtMs: number } {
  return (
    typeof value === "object" &&
    value !== null &&
    (value as { type?: unknown }).type === "clockProbe" &&
    Number.isInteger((value as { probedAtMs?: unknown }).probedAtMs)
  );
}

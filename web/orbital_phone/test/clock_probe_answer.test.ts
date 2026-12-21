// Tests for the page's answer to the host's clock probes, with a clock the test sets

import assert from "node:assert/strict";
import { test } from "node:test";

import { answerClockProbe } from "../src/clock_probe_answer.ts";
import type { ClockReading } from "../src/host_clock_anchor.ts";

const PROBE = JSON.stringify({ type: "clockProbe", probedAtMs: 1234 });

// A clock that reads the given times one after another
function makeClock(...readings: ClockReading[]): () => ClockReading {
  return () => readings.shift()!;
}

test("answers a probe with its time and the readings at its arrival and at the answer", () => {
  // When: a probe arrives at 1240.25 on the host game clock as the page reads it, and is answered at 1240.75
  const answer = answerClockProbe(
    PROBE,
    makeClock({ ms: 1240.25, readsHostClock: true }, { ms: 1240.75, readsHostClock: true }),
  );

  // Then: the answer tells the probe's time and both readings
  assert.deepEqual(JSON.parse(answer!), {
    type: "clockProbeAnswer",
    probedAtMs: 1234,
    receivedAtMs: 1240.25,
    answeredAtMs: 1240.75,
    readsHostClock: true,
  });
});

test("tells that it read its own clock before it reads the host game clock", () => {
  // When: a probe is answered with readings of the page's own clock
  const answer = answerClockProbe(PROBE, makeClock({ ms: 17, readsHostClock: false }, { ms: 18, readsHostClock: false }));

  // Then: the answer tells so
  assert.equal(JSON.parse(answer!).readsHostClock, false);
});

test("gives no answer to a text that is no JSON", () => {
  // When: a text that is no JSON arrives
  const answer = answerClockProbe("no probe", makeClock({ ms: 1, readsHostClock: false }));

  // Then: there is no answer
  assert.equal(answer, undefined);
});

test("gives no answer to a message of another type", () => {
  // When: a message of another type arrives
  const text = JSON.stringify({ type: "gameStarted", probedAtMs: 1234 });
  const answer = answerClockProbe(text, makeClock({ ms: 1, readsHostClock: false }));

  // Then: there is no answer
  assert.equal(answer, undefined);
});

test("gives no answer to a probe without a whole time", () => {
  // When: a probe with a fraction of a millisecond arrives
  const text = JSON.stringify({ type: "clockProbe", probedAtMs: 12.5 });
  const answer = answerClockProbe(text, makeClock({ ms: 1, readsHostClock: false }));

  // Then: there is no answer
  assert.equal(answer, undefined);
});

// Tests for the recorded inputs of a page

import assert from "node:assert/strict";
import { test } from "node:test";

import { NO_INPUTS, recordRound, recordStart, recordTap } from "../src/recorded_inputs.ts";

test("records the player who pressed start", () => {
  // When: Player A's start is recorded
  const inputs = recordStart(NO_INPUTS, "Player A");

  // Then: Player A is the starter
  assert.equal(inputs.starter, "Player A");
});

test("records the round of the game that started", () => {
  // When: the round 1 is recorded
  const inputs = recordRound(NO_INPUTS, 1);

  // Then: it is the round
  assert.equal(inputs.round, 1);
});

test("adds each tap after those before", () => {
  const first = { player: "Player A", foodId: 3, target: { x: 12, y: 8 }, atMs: 700 };
  const second = { player: "Player A", foodId: 5, target: { x: 2, y: 4 }, atMs: 900 };

  // When: two taps are recorded one after the other
  const inputs = recordTap(recordTap(NO_INPUTS, first), second);

  // Then: they are in that order
  assert.deepEqual(inputs.taps, [first, second]);
});

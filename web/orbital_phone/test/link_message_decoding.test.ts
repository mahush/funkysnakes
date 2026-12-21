// Tests for reading the fields the page needs of the link's texts

import assert from "node:assert/strict";
import { test } from "node:test";

import { decodeGameStarted } from "../src/link_message_decoding.ts";

test("decodes the round and t0 of a start of a game", () => {
  // When: the host's start of round 1 at t0 5200 is decoded, in the codec's form
  const started = decodeGameStarted(
    '{"type":"gameStarted","round":1,"t0Ms":5200,"prospect":null,"foodView":{"food":[]}}',
  );

  // Then: it gives the round and t0
  assert.deepEqual(started, { round: 1, t0Ms: 5200 });
});

test("decodes nothing of a text of another type", () => {
  // When: a conclusion is decoded as a start
  const started = decodeGameStarted('{"type":"roundConcluded","round":1,"result":{"winner":null}}');

  // Then: it gives nothing
  assert.equal(started, undefined);
});

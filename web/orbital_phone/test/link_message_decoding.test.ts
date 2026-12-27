// Tests for reading the fields the page needs of the link's texts

import assert from "node:assert/strict";
import { test } from "node:test";

import { decodeFoodView, decodeGameStarted, decodeStartRejected } from "../src/link_message_decoding.ts";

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

test("decodes the food of a food view", () => {
  // When: the phone's report of food 3 at (12, 8) is decoded, in the codec's form
  const view = decodeFoodView('{"type":"foodView","food":[{"id":3,"position":{"x":12,"y":8}}]}');

  // Then: it gives the food by id
  assert.deepEqual(view, { food: [{ id: 3, position: { x: 12, y: 8 } }] });
});

test("decodes no food view of a report of another type", () => {
  // When: a conclusion is decoded as a food view
  const view = decodeFoodView('{"type":"roundConcluded","round":1,"result":{"winner":null}}');

  // Then: it gives nothing
  assert.equal(view, undefined);
});

test("decodes the player and reason of a rejected start", () => {
  // When: the phone's report of Player A's start, rejected as the game already started, is decoded
  const rejected = decodeStartRejected('{"type":"startRejected","player":"Player A","reason":"alreadyStarted"}');

  // Then: it gives the player and the reason
  assert.deepEqual(rejected, { player: "Player A", reason: "alreadyStarted" });
});

test("decodes no rejected start of a report of another type", () => {
  // When: a food view is decoded as a rejected start
  const rejected = decodeStartRejected('{"type":"foodView","food":[]}');

  // Then: it gives nothing
  assert.equal(rejected, undefined);
});

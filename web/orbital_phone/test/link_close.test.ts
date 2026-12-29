// Tests for what the page tells the player when the link closed

import assert from "node:assert/strict";
import { test } from "node:test";

import { describeLinkClose } from "../src/link_close.ts";

test("names every case of a link that did not open", () => {
  // When: a link that did not open is described
  const text = describeLinkClose({ opened: false, code: 1006, reason: "" });

  // Then: the player is told what may be the cause
  assert.equal(text, "Not joined: the seat is taken, a game is running, or the host can't be reached.");
});

test("tells that the player did not join when the host refused it", () => {
  // When: the host closed a link that was open because the phone may not join
  const text = describeLinkClose({ opened: true, code: 4001, reason: "the join was refused" });

  // Then: the player is told what may be the cause
  assert.equal(text, "Not joined: the seat is taken, a game is running, or the host can't be reached.");
});

test("tells code and reason of a link that closed later", () => {
  // When: the close of a link that was open is described
  const text = describeLinkClose({ opened: true, code: 1008, reason: "the link failed" });

  // Then: it says how it closed
  assert.equal(text, "The link closed with code 1008: the link failed");
});

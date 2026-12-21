// Tests for looking up a position by food id

import assert from "node:assert/strict";
import { test } from "node:test";

import { positionOf } from "../src/food_view.ts";

const VIEW = {
  food: [
    { id: 3, position: { x: 12, y: 8 } },
    { id: 5, position: { x: 2, y: 4 } },
  ],
};

test("gives the position of the food the view gives the id", () => {
  // When: food 5 is looked up
  const position = positionOf(VIEW, 5);

  // Then: it is at (2, 4)
  assert.deepEqual(position, { x: 2, y: 4 });
});

test("gives nothing for an id not in the view", () => {
  // When: food 4 is looked up, which the view does not give
  const position = positionOf(VIEW, 4);

  // Then: there is no position
  assert.equal(position, undefined);
});

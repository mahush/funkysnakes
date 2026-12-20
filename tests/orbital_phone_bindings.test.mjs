// Tests for the JavaScript bindings of the WebAssembly phone; run by ctest of an Emscripten build, with the path of the
// module as the environment variable ORBITAL_PHONE_MODULE

import assert from "node:assert/strict";
import { test } from "node:test";
import { pathToFileURL } from "node:url";

const createOrbitalPhone = (await import(pathToFileURL(process.env.ORBITAL_PHONE_MODULE).href)).default;
const module = await createOrbitalPhone();

// A phone of Player A, and the texts it gives the host and the player's side, in order
function makePhone() {
  const toHost = [];
  const toPlayer = [];
  const phone = new module.JsonPhone("Player A", (text) => toHost.push(text), (text) => toPlayer.push(text));
  return { phone, toHost, toPlayer };
}

const GAME_STARTED = JSON.stringify({ type: "gameStarted", round: 1, t0Ms: 1000, prospect: null, foodView: { food: [] } });

test("gives the host the start as text", () => {
  const { phone, toHost } = makePhone();

  phone.start(1);

  assert.deepEqual(toHost, ['{"type":"start","player":"Player A","round":1}']);
  phone.delete();
});

test("returns undefined for a message of the host", () => {
  const { phone } = makePhone();

  const error = phone.receive(GAME_STARTED);

  assert.equal(error, undefined);
  phone.delete();
});

test("returns the reason for a text that is no message of the host", () => {
  const { phone, toPlayer } = makePhone();

  const error = phone.receive("no message");

  assert.equal(error, "the text is no JSON object");
  assert.deepEqual(toPlayer, []);
  phone.delete();
});

// A time from a clock offset not yet known must not reach the phone
test("refuses a time that is no finite number, and stays usable", () => {
  const { phone, toHost } = makePhone();

  assert.throws(() => phone.transmitAtDueOpportunities(NaN), { name: "RangeError", message: /finite number/ });
  assert.throws(() => phone.submit(12, 8, Infinity), { name: "RangeError", message: /finite number/ });
  phone.start(1);

  assert.deepEqual(toHost, ['{"type":"start","player":"Player A","round":1}']);
  phone.delete();
});

test("refuses a player that is no valid UTF-8", () => {
  assert.throws(() => new module.JsonPhone("Player \uD800", () => {}, () => {}), {
    name: "TypeError",
    message: /valid UTF-8/,
  });
});

// A time just before an opportunity's must not reach it
test("cuts off the fraction of a time", () => {
  const { phone, toHost } = makePhone();
  phone.receive(GAME_STARTED);
  phone.submit(12, 8, 1000);

  phone.transmitAtDueOpportunities(1199.99);
  const before = toHost.length;
  phone.transmitAtDueOpportunities(1200);

  assert.equal(before, 1);
  assert.equal(JSON.parse(toHost[1]).type, "orderTransmitted");
  phone.delete();
});

// Tests for the phone session, with a phone and a platform that record what they are given

import assert from "node:assert/strict";
import { test } from "node:test";

import type { JsonPhone, TakeTextFn } from "../src/orbital_phone_module.ts";
import { DUE_OPPORTUNITIES_CALL_INTERVAL_MS, PhoneSession } from "../src/phone_session.ts";

const GAME_STARTED = JSON.stringify({
  type: "gameStarted",
  round: 1,
  t0Ms: 5000,
  prospect: null,
  foodView: { food: [] },
});
const FOOD_VIEW = JSON.stringify({ type: "foodView", food: [{ id: 3, position: { x: 12, y: 8 } }] });
const ROUND_CONCLUDED = JSON.stringify({ type: "roundConcluded", round: 1, result: { winner: null } });

// A phone that records its calls and gives the texts it is told to; it refuses texts that are not JSON
class RecordingPhone implements JsonPhone {
  calls: string[] = [];
  sendToHost: TakeTextFn = () => {};
  reportToPlayer: TakeTextFn = () => {};

  receive(text: string): string | undefined {
    this.calls.push(`receive ${text}`);
    try {
      JSON.parse(text);
      return undefined;
    } catch {
      return "no JSON";
    }
  }
  start(round: number): void {
    this.calls.push(`start ${round}`);
  }
  transmitAtDueOpportunities(hostTimeMs: number): void {
    this.calls.push(`transmitAtDueOpportunities ${hostTimeMs}`);
  }
  submit(x: number, y: number, hostTimeMs: number): void {
    this.calls.push(`submit ${x} ${y} ${hostTimeMs}`);
  }
  delete(): void {
    this.calls.push("delete");
  }
}

// A session on a phone and a platform whose clock is set by the test and whose repeated function the test calls
function makeSession(overrides: { sendToHost?: TakeTextFn; showToPlayer?: TakeTextFn } = {}) {
  const phone = new RecordingPhone();
  const platform = {
    localTimeMs: 0,
    sent: [] as string[],
    shown: [] as string[],
    linkFailures: [] as string[],
    repeated: undefined as { intervalMs: number; fn: () => void } | undefined,
    stopped: false,
  };
  const session = new PhoneSession(
    (sendToHost, reportToPlayer) => {
      phone.sendToHost = sendToHost;
      phone.reportToPlayer = reportToPlayer;
      return phone;
    },
    {
      sendToHost: overrides.sendToHost ?? ((text) => platform.sent.push(text)),
      showToPlayer: overrides.showToPlayer ?? ((text) => platform.shown.push(text)),
      failLink: (reason) => platform.linkFailures.push(reason),
      readLocalClockMs: () => platform.localTimeMs,
      repeatEvery: (intervalMs, fn) => {
        platform.repeated = { intervalMs, fn };
        return () => {
          platform.stopped = true;
        };
      },
    },
  );
  return { session, phone, platform };
}

test("hands each text of the host to the phone", () => {
  const { session, phone, platform } = makeSession();

  // When: the host's start of the game arrives
  session.receive(GAME_STARTED);

  // Then: the phone took it, and the link stands
  assert.deepEqual(phone.calls, [`receive ${GAME_STARTED}`]);
  assert.deepEqual(platform.linkFailures, []);
});

test("fails the link with a text that is no message of the host", () => {
  const { session, platform } = makeSession();

  // When: a text arrives that the phone refuses
  session.receive("not a message");

  // Then: the link fails with the phone's reason, and the phone is not called to transmit
  assert.deepEqual(platform.linkFailures, ["the host sent no message: no JSON"]);
  assert.equal(platform.repeated, undefined);
});

test("calls the phone to transmit every few milliseconds from the start of the game", () => {
  const { session, platform } = makeSession();

  // When: the host's start of the game arrives
  session.receive(GAME_STARTED);

  // Then: the phone is called every 10 ms from now on
  assert.equal(platform.repeated?.intervalMs, DUE_OPPORTUNITIES_CALL_INTERVAL_MS);
});

test("reads the host clock as t0 when the start arrived, and on from there by the page's clock", () => {
  // Given: the start of a game at t0 5000 arrived when the page's clock read 300
  const { session, phone, platform } = makeSession();
  platform.localTimeMs = 300;
  session.receive(GAME_STARTED);

  // When: 250 ms pass on the page's clock and the phone is called
  platform.localTimeMs = 550;
  platform.repeated!.fn();

  // Then: the phone transmits at the host time 5250
  assert.equal(phone.calls.at(-1), "transmitAtDueOpportunities 5250");
});

test("anchors the host clock at the start's arrival, before the phone took it", () => {
  // Given: a phone that takes 40 ms on the page's clock for each text
  const { session, phone, platform } = makeSession();
  const receive = phone.receive.bind(phone);
  phone.receive = (text) => {
    platform.localTimeMs += 40;
    return receive(text);
  };

  // When: the start arrives at 300 on the page's clock and the phone is called at 300 again
  platform.localTimeMs = 300;
  session.receive(GAME_STARTED);
  platform.localTimeMs = 300;
  platform.repeated!.fn();

  // Then: the host clock reads t0
  assert.equal(phone.calls.at(-1), "transmitAtDueOpportunities 5000");
});

test("keeps the clock of the first start, as the phone takes only that one", () => {
  // Given: a game started when the page's clock read 300
  const { session, phone, platform } = makeSession();
  platform.localTimeMs = 300;
  session.receive(GAME_STARTED);
  const repeated = platform.repeated;

  // When: another start arrives later and the phone is called at 900
  platform.localTimeMs = 900;
  session.receive(GAME_STARTED);
  platform.repeated!.fn();

  // Then: the calls and the clock stay those of the first start
  assert.equal(platform.repeated, repeated);
  assert.equal(phone.calls.at(-1), "transmitAtDueOpportunities 5600");
});

test("shows each report of the phone to the player", () => {
  const { phone, platform } = makeSession();

  // When: the phone reports the conclusion
  phone.reportToPlayer(ROUND_CONCLUDED);

  // Then: the player is shown it
  assert.deepEqual(platform.shown, [ROUND_CONCLUDED]);
});

test("starts the game of the given round", () => {
  const { session, phone } = makeSession();

  // When: the player starts round 1
  session.start(1);

  // Then: the phone starts it
  assert.deepEqual(phone.calls, ["start 1"]);
});

test("submits the ordered food's position after transmitting at the due opportunities, at one host time", () => {
  // Given: a game started at t0 5000 when the page's clock read 300, and food 3 at (12, 8) in the reported view
  const { session, phone, platform } = makeSession();
  platform.localTimeMs = 300;
  session.receive(GAME_STARTED);
  phone.reportToPlayer(FOOD_VIEW);
  phone.calls = [];

  // When: the player orders food 3 at 1000 on the page's clock
  platform.localTimeMs = 1000;
  const target = session.order(3);

  // Then: the phone transmits at host time 5700 and then submits (12, 8) at it
  assert.deepEqual(target, { submitted: { x: 12, y: 8 } });
  assert.deepEqual(phone.calls, ["transmitAtDueOpportunities 5700", "submit 12 8 5700"]);
});

test("submits nothing for an id not in the last reported food view", () => {
  // Given: a game whose food 3 the phone reported, and then a food view without it
  const { session, phone } = makeSession();
  session.receive(GAME_STARTED);
  phone.reportToPlayer(FOOD_VIEW);
  phone.reportToPlayer(JSON.stringify({ type: "foodView", food: [] }));
  phone.calls = [];

  // When: the player orders food 3
  const target = session.order(3);

  // Then: nothing is submitted, as the id is not in the view
  assert.deepEqual(target, { notSubmitted: "foodIdNotInView" });
  assert.deepEqual(phone.calls, []);
});

test("submits nothing before the game started", () => {
  const { session, phone } = makeSession();

  // When: the player orders food 3 before any start
  const target = session.order(3);

  // Then: nothing is submitted, as the game has not started
  assert.deepEqual(target, { notSubmitted: "gameNotStarted" });
  assert.deepEqual(phone.calls, []);
});

test("submits nothing once the link closed", () => {
  // Given: a game with food 3 in the reported view, whose link closed
  const { session, phone } = makeSession();
  session.receive(GAME_STARTED);
  phone.reportToPlayer(FOOD_VIEW);
  session.close();
  phone.calls = [];

  // When: the player orders food 3
  const target = session.order(3);

  // Then: nothing is submitted, as the link is closed
  assert.deepEqual(target, { notSubmitted: "linkClosed" });
  assert.deepEqual(phone.calls, []);
});

test("tells that the game started once the host's start arrived", () => {
  const { session } = makeSession();

  // When: the host's start of the game arrives
  session.receive(GAME_STARTED);

  // Then: the game started
  assert.equal(session.hasGameStarted(), true);
});

test("fails the link when a send to the host throws, instead of throwing into the phone", () => {
  const { phone, platform } = makeSession({
    sendToHost: () => {
      throw new Error("the socket is closed");
    },
  });

  // When/Then: the phone sends to the host without an exception reaching it
  assert.doesNotThrow(() => phone.sendToHost('{"type":"start"}'));

  // Then: the link fails with the error
  assert.deepEqual(platform.linkFailures, ["Error: the socket is closed"]);
});

test("fails the link when showing a report throws, instead of throwing into the phone", () => {
  const { phone, platform } = makeSession({
    showToPlayer: () => {
      throw new Error("no page");
    },
  });

  // When/Then: the phone reports to the player without an exception reaching it
  assert.doesNotThrow(() => phone.reportToPlayer(ROUND_CONCLUDED));

  // Then: the link fails with the error
  assert.deepEqual(platform.linkFailures, ["Error: no page"]);
});

test("frees the phone when closed and takes nothing afterwards", () => {
  // Given: a running game
  const { session, phone, platform } = makeSession();
  session.receive(GAME_STARTED);

  // When: the session closes and the host's text and the repeated call still come
  session.close();
  session.receive(ROUND_CONCLUDED);
  platform.repeated!.fn();

  // Then: the calls stopped, and the phone was freed and called no more
  assert.equal(platform.stopped, true);
  assert.deepEqual(phone.calls, [`receive ${GAME_STARTED}`, "delete"]);
});

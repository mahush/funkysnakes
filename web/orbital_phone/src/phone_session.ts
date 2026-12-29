// Phone session: the WebAssembly phone of one player during one game, driven as the page's platform needs it
//
// Platform code without meaning, free of the DOM and the WebSocket, which the page passes in. It hands each text of the
// host to the phone and calls the phone to transmit at its due opportunities from the game's start until the link
// closes, often enough that the phone holds every schedule rule: a call without a due opportunity transmits nothing.
// The player starts the game and orders by food id, which the session looks up in the last food view the phone
// reported. The session records the player's start and taps before the phone takes them (recorded_inputs.ts).

import type { FoodView } from "./food_view.ts";
import { positionOf } from "./food_view.ts";
import type { ClockReading, HostClockAnchor } from "./host_clock_anchor.ts";
import { hostTimeAt } from "./host_clock_anchor.ts";
import { decodeFoodView, decodeGameStarted, decodeStartRejected } from "./link_message_decoding.ts";
import type { JsonPhone, Point, TakeTextFn } from "./orbital_phone_module.ts";
import type { RecordedInputs } from "./recorded_inputs.ts";
import { NO_INPUTS, recordRound, recordStart, recordTap } from "./recorded_inputs.ts";

/**
 * How often the session calls the phone to transmit at its due opportunities, in milliseconds; it bounds how late
 * a transmission leaves after its opportunity, well within a step interval (pacing_policy::STEP_INTERVAL)
 */
export const DUE_OPPORTUNITIES_CALL_INTERVAL_MS = 10;

/**
 * Stops what was started repeating
 */
export type StopFn = () => void;

/**
 * What the session runs on; the page passes in the browser's
 */
export interface SessionPlatform {
  /** Takes each text to the host; may throw */
  sendToHost: TakeTextFn;
  /** Shows each report to the player; may throw */
  showToPlayer: TakeTextFn;
  /** Fails the link to the host, which closes it */
  failLink: (reason: string) => void;
  /** The page's own clock, in milliseconds */
  readLocalClockMs: () => number;
  /** Calls a function every given number of milliseconds, until stopped */
  repeatEvery: (intervalMs: number, fn: () => void) => StopFn;
}

/**
 * What became of an order: the position submitted, or why nothing was
 */
export type OrderOutcome =
  | { readonly submitted: Point }
  | { readonly notSubmitted: "linkClosed" | "gameNotStarted" | "foodIdNotInView" };

/**
 * Makes the phone of a player, which gives its texts to the given callables
 */
export type MakePhoneFn = (sendToHost: TakeTextFn, reportToPlayer: TakeTextFn) => JsonPhone;

export class PhoneSession {
  readonly #player: string;
  readonly #phone: JsonPhone;
  readonly #platform: SessionPlatform;
  #anchor: HostClockAnchor | undefined;
  #foodView: FoodView = { food: [] };
  #recordedInputs: RecordedInputs = NO_INPUTS;  // Without the starter, which follows from the starts
  // Starts of this page that the host did not reject: each start starts the game, is rejected, or is ignored by the host
  // before both seats are taken, which the page does not learn
  #startsNotRejected = 0;
  #stopCalls: StopFn | undefined;  // Of the calls to transmit, once the game started
  #closed = false;

  /**
   * The phone's callbacks must not throw: an error in one fails the link instead
   */
  constructor(player: string, makePhone: MakePhoneFn, platform: SessionPlatform) {
    this.#player = player;
    this.#platform = platform;
    this.#phone = makePhone(
      this.#withLinkFailedOnError(platform.sendToHost),
      this.#withLinkFailedOnError((text) => this.#report(text)),
    );
  }

  /**
   * @brief Take a text of the host; one that is no message of the host fails the link
   */
  receive(text: string): void {
    if (this.#closed) {
      return;
    }
    const arrivedAtMs = this.#platform.readLocalClockMs();  // Before the phone's work on it
    const error = this.#phone.receive(text);
    if (error !== undefined) {
      this.#platform.failLink(`the host sent no message: ${error}`);
      return;
    }
    const started = decodeGameStarted(text);
    // The phone takes the first start only, so the clock is anchored once
    if (started !== undefined && this.#anchor === undefined) {
      this.#anchor = { t0Ms: started.t0Ms, startArrivedAtMs: arrivedAtMs };
      this.#recordedInputs = recordRound(this.#recordedInputs, started.round);
      this.#stopCalls = this.#platform.repeatEvery(DUE_OPPORTUNITIES_CALL_INTERVAL_MS, () =>
        this.#transmitAtDueOpportunities(),
      );
    }
  }

  /**
   * @brief The player starts the game
   *
   * @param round Identity of the round to start
   */
  start(round: number): void {
    if (this.#closed) {
      return;
    }
    this.#startsNotRejected += 1;
    this.#phone.start(round);
  }

  /**
   * @brief The player orders the food of an id; the phone submits its position at the host time read now, after
   *        transmitting at the opportunities due by then (T3)
   *
   * @return The position submitted, or why nothing was: the link closed, the game did not start yet, or the id is not
   *         in the last food view
   */
  order(foodId: number): OrderOutcome {
    if (this.#closed) {
      return { notSubmitted: "linkClosed" };
    }
    if (this.#anchor === undefined) {
      return { notSubmitted: "gameNotStarted" };
    }
    const target = positionOf(this.#foodView, foodId);
    if (target === undefined) {
      return { notSubmitted: "foodIdNotInView" };
    }
    const hostTimeMs = hostTimeAt(this.#anchor, this.#platform.readLocalClockMs());
    this.#recordedInputs = recordTap(this.#recordedInputs, {
      player: this.#player,
      foodId,
      target,
      // In whole milliseconds, as the phone takes the time: a fraction is cut off (json_phone_bindings.cpp)
      atMs: Math.floor(hostTimeMs) - this.#anchor.t0Ms,
    });
    this.#phone.transmitAtDueOpportunities(hostTimeMs);
    this.#phone.submit(target.x, target.y, hostTimeMs);
    return { submitted: target };
  }

  /**
   * @brief What the page's clock reads now: the host game clock as the phone reads it from the game's start on, before
   *        that the page's own clock
   */
  readClock(): ClockReading {
    const localTimeMs = this.#platform.readLocalClockMs();
    return this.#anchor === undefined
      ? { ms: localTimeMs, readsHostClock: false }
      : { ms: hostTimeAt(this.#anchor, localTimeMs), readsHostClock: true };
  }

  /**
   * @brief Whether the host told that the game started
   */
  hasGameStarted(): boolean {
    return this.#anchor !== undefined;
  }

  /**
   * @brief What the player did so far, as recorded before the phone took it
   */
  recordedInputs(): RecordedInputs {
    return this.#startsNotRejected > 0 ? recordStart(this.#recordedInputs, this.#player) : this.#recordedInputs;
  }

  /**
   * @brief The link closed: stop and free the phone; nothing takes effect afterwards
   */
  close(): void {
    if (this.#closed) {
      return;
    }
    this.#closed = true;
    this.#stopCalls?.();
    this.#phone.delete();
  }

  #transmitAtDueOpportunities(): void {
    if (this.#closed || this.#anchor === undefined) {
      return;
    }
    this.#phone.transmitAtDueOpportunities(hostTimeAt(this.#anchor, this.#platform.readLocalClockMs()));
  }

  #report(text: string): void {
    this.#foodView = decodeFoodView(text) ?? this.#foodView;
    if (decodeStartRejected(text) !== undefined) {
      this.#startsNotRejected -= 1;
    }
    this.#platform.showToPlayer(text);
  }

  // The function, failing the link instead of throwing
  #withLinkFailedOnError(fn: TakeTextFn): TakeTextFn {
    return (text) => {
      try {
        fn(text);
      } catch (error) {
        this.#platform.failLink(String(error));
      }
    };
  }
}

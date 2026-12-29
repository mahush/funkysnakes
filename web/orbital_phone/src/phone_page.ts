// Orbital Orders phone page: loads the WebAssembly phone and connects it to the host the page came from, as the player
// joins as Player A or Player B. The player starts the game and orders food by the id the shared screen shows; the page
// shows what happens on the link and what the phone reports, as text. A player who was not joined, or whose link closed
// before a game started, can join again.
//
// The page holds no rule of the game: whatever the host sends goes to the phone composition. Beside the link, it answers
// the host's probes of its clock on a connection of their own, which shows nothing to the player.

import { answerClockProbe } from "./clock_probe_answer.ts";
import { describeLinkClose } from "./link_close.ts";
import { loadOrbitalPhone } from "./orbital_phone_module.ts";
import type { OrbitalPhoneModule, TakeTextFn } from "./orbital_phone_module.ts";
import type { OrderOutcome } from "./phone_session.ts";
import { PhoneSession } from "./phone_session.ts";

// The host plays one game, of round 1, as the runners do
const ROUND = 1;

const events = document.getElementById("events")!;
const joinButtons = [...document.querySelectorAll<HTMLButtonElement>("button.join")];
const startButton = document.getElementById("start") as HTMLButtonElement;
const orderForm = document.getElementById("order") as HTMLFormElement;
const foodIdInput = document.getElementById("food-id") as HTMLInputElement;
const orderButton = document.getElementById("order-button") as HTMLButtonElement;
const recordedInputsLink = document.getElementById("recorded-inputs") as HTMLAnchorElement;

function show(text: string): void {
  const item = document.createElement("li");
  item.textContent = text;
  events.append(item);
}

async function loadPhoneOrShowWhy(): Promise<OrbitalPhoneModule | undefined> {
  try {
    return await loadOrbitalPhone(new URL("../orbital_phone.mjs", import.meta.url).href);
  } catch (error) {
    show(`The WebAssembly phone cannot be loaded (are orbital_phone.mjs and .wasm beside the page?): ${error}`);
    return undefined;
  }
}

function describe(foodId: number, outcome: OrderOutcome): string {
  if ("submitted" in outcome) {
    return `Ordered food ${foodId} at (${outcome.submitted.x}, ${outcome.submitted.y})`;
  }
  switch (outcome.notSubmitted) {
    case "linkClosed":
      return "Not ordered: the link to the host is closed";
    case "gameNotStarted":
      return "Not ordered: the game has not started";
    case "foodIdNotInView":
      return `Not ordered: no food has the id ${foodId}`;
  }
}

function setJoinEnabled(enabled: boolean): void {
  for (const button of joinButtons) {
    button.disabled = !enabled;
  }
}

function setPlayEnabled(enabled: boolean): void {
  startButton.disabled = !enabled;
  foodIdInput.disabled = !enabled;
  orderButton.disabled = !enabled;
}

// Answers the host's clock probes; a text that is no probe closes the connection
function answerClockProbes(player: string, session: PhoneSession): WebSocket {
  const clockConnection = new WebSocket(`ws://${location.host}/clock?player=${encodeURIComponent(player)}`);
  clockConnection.onmessage = (message: MessageEvent<string>) => {
    const answer = answerClockProbe(message.data, () => session.readClock());
    if (answer === undefined) {
      clockConnection.close();
      return;
    }
    clockConnection.send(answer);
  };
  return clockConnection;
}

function connect(module: OrbitalPhoneModule, player: string): void {
  const link = new WebSocket(`ws://${location.host}/link?player=${encodeURIComponent(player)}`);
  const makePhone = (sendToHost: TakeTextFn, reportToPlayer: TakeTextFn) =>
    new module.JsonPhone(player, sendToHost, reportToPlayer);
  const session = new PhoneSession(player, makePhone, {
    sendToHost: (text) => link.send(text),
    showToPlayer: (text) => show(`For the player: ${text}`),
    failLink: (reason) => {
      show(`The link failed: ${reason}`);
      link.close();
    },
    readLocalClockMs: () => performance.now(),
    repeatEvery: (intervalMs, fn) => {
      const timer = setInterval(fn, intervalMs);
      return () => clearInterval(timer);
    },
  });

  startButton.onclick = () => session.start(ROUND);
  // The recorded inputs are taken when the link is clicked, so they hold every tap up to then
  recordedInputsLink.onclick = () => {
    const text = JSON.stringify(session.recordedInputs(), null, 2);
    if (recordedInputsLink.href.startsWith("blob:")) {
      URL.revokeObjectURL(recordedInputsLink.href);  // Of the click before
    }
    recordedInputsLink.href = URL.createObjectURL(new Blob([text], { type: "application/json" }));
    recordedInputsLink.download = `orbital-orders-recorded-inputs-${player.replaceAll(" ", "-")}.json`;
  };
  orderForm.onsubmit = (event: SubmitEvent) => {
    event.preventDefault();
    const foodId = foodIdInput.valueAsNumber;
    show(describe(foodId, session.order(foodId)));
    foodIdInput.value = "";
  };

  // A browser delays the timers of a hidden page, often to a second or more, so the phone transmits late until it is
  // shown again; the player sees why their orders come late
  document.onvisibilitychange = () => {
    if (!session.hasGameStarted() || link.readyState !== WebSocket.OPEN) {
      return;
    }
    show(
      document.hidden
        ? "The page is hidden: the browser may delay it, so orders may reach the host late"
        : "The page is shown again",
    );
  };

  // Opened after the link, as the host probes only a phone that connected
  let clockConnection: WebSocket | undefined;
  link.onopen = () => {
    show(`Connected to the host as ${player}`);
    setPlayEnabled(true);
    clockConnection = answerClockProbes(player, session);
  };
  link.onmessage = (message: MessageEvent<string>) => {
    show(`From the host: ${message.data}`);
    session.receive(message.data);
    startButton.disabled = session.hasGameStarted();
  };
  link.onclose = (event: CloseEvent) => {
    clockConnection?.close();
    show(describeLinkClose({ opened: clockConnection !== undefined, code: event.code, reason: event.reason }));
    setPlayEnabled(false);
    session.close();
    // Joining again would replace the recorded inputs of a game that started
    setJoinEnabled(!session.hasGameStarted());
  };
}

const module = await loadPhoneOrShowWhy();
if (module !== undefined) {
  show("The WebAssembly phone is loaded");
  for (const button of joinButtons) {
    button.onclick = () => {
      setJoinEnabled(false);
      connect(module, button.value);
    };
  }
  setJoinEnabled(true);
}

// Orbital Orders phone page: loads the WebAssembly phone and connects it to the host the page came from, as the player
// named in its address (?player=Player%20A). It shows what happens on the link; once the game started, the phone
// transmits at its opportunities.
//
// The page holds no rule of the game: whatever the host sends goes to the phone composition.

import { loadOrbitalPhone } from "./orbital_phone_module.ts";
import type { OrbitalPhoneModule, TakeTextFn } from "./orbital_phone_module.ts";
import { PhoneSession } from "./phone_session.ts";

const events = document.getElementById("events")!;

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

function connect(module: OrbitalPhoneModule, player: string): void {
  const link = new WebSocket(`ws://${location.host}/link?player=${encodeURIComponent(player)}`);
  const makePhone = (sendToHost: TakeTextFn, reportToPlayer: TakeTextFn) =>
    new module.JsonPhone(player, sendToHost, reportToPlayer);
  const session = new PhoneSession(makePhone, {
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

  link.onopen = () => show(`Connected to the host as ${player}`);
  link.onmessage = (message: MessageEvent<string>) => {
    show(`From the host: ${message.data}`);
    session.receive(message.data);
  };
  link.onclose = (event: CloseEvent) => {
    show(`The link closed with code ${event.code}${event.reason ? `: ${event.reason}` : ""}`);
    session.close();
  };
}

const player = new URLSearchParams(location.search).get("player");
if (player === null) {
  show("No player in the address: open the page with ?player=Player%20A");
} else {
  const module = await loadPhoneOrShowWhy();
  if (module !== undefined) {
    show("The WebAssembly phone is loaded");
    connect(module, player);
  }
}

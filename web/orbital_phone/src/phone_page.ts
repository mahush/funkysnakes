// Orbital Orders phone page: loads the WebAssembly phone and connects it to the host the page came from, as the player
// named in its address (?player=Player%20A). It shows what happens on the link and plays nothing yet.
//
// The page holds no rule of the game: whatever the host sends goes to the phone composition.

import { loadOrbitalPhone } from "./orbital_phone_module.ts";
import type { OrbitalPhoneModule } from "./orbital_phone_module.ts";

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
  // The phone's callbacks must not throw: an error in one fails the link instead
  const failLink = (error: unknown) => {
    show(`The link failed: ${error}`);
    link.close();
  };
  const sendToHost = (text: string) => {
    try {
      link.send(text);
    } catch (error) {
      failLink(error);
    }
  };
  const reportToPlayer = (text: string) => {
    try {
      show(`For the player: ${text}`);
    } catch (error) {
      failLink(error);
    }
  };
  const phone = new module.JsonPhone(player, sendToHost, reportToPlayer);

  link.onopen = () => show(`Connected to the host as ${player}`);
  link.onmessage = (message: MessageEvent<string>) => {
    const error = phone.receive(message.data);
    if (error !== undefined) {
      failLink(`the host sent no message: ${error}`);
    } else {
      show(`From the host: ${JSON.parse(message.data).type}`);
    }
  };
  link.onclose = (event: CloseEvent) => {
    show(`The link closed with code ${event.code}${event.reason ? `: ${event.reason}` : ""}`);
    phone.delete();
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

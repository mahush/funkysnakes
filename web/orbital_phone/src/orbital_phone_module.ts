// The WebAssembly phone's JavaScript module (orbital_phone.mjs, built with Emscripten), as the page uses it: its
// bindings and their rules are stated in realizations/orbital_websocket/json_phone_bindings.cpp

/**
 * Takes a text the phone gives; must not throw, as the callbacks of the phone composition must not
 */
export type TakeTextFn = (text: string) => void;

/**
 * A board position
 */
export interface Point {
  readonly x: number;
  readonly y: number;
}

/**
 * The JSON phone: the phone composition behind JSON text (realizations/orbital_websocket/json_phone.hpp)
 */
export interface JsonPhone {
  /** Takes a message of the host; returns why the text is no message of the host, undefined if it is one */
  receive(text: string): string | undefined;
  start(round: number): void;
  transmitAtDueOpportunities(hostTimeMs: number): void;
  submit(x: number, y: number, hostTimeMs: number): void;
  /** Frees the phone; no other function is called afterwards */
  delete(): void;
}

export interface OrbitalPhoneModule {
  JsonPhone: new (player: string, sendToHost: TakeTextFn, reportToPlayer: TakeTextFn) => JsonPhone;
}

/**
 * @brief Load the WebAssembly phone from beside the page
 *
 * @param moduleUrl Address of orbital_phone.mjs; its .wasm lies beside it
 */
export async function loadOrbitalPhone(moduleUrl: string): Promise<OrbitalPhoneModule> {
  const { default: createOrbitalPhone } = await import(moduleUrl);
  return (await createOrbitalPhone()) as OrbitalPhoneModule;
}

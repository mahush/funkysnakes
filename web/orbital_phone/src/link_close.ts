// Link close - what the page tells the player when the link to the host closed
//
// Platform code without meaning, free of the DOM and the WebSocket.

/**
 * How a link closed, as the browser tells
 */
export interface LinkClose {
  readonly opened: boolean;
  readonly code: number;
  readonly reason: string;
}

// The browser hides why a connection did not open, so the text names every case
const NOT_JOINED = "Not joined: the seat is taken, a game is running, or the host can't be reached.";

export function describeLinkClose(close: LinkClose): string {
  if (!close.opened) {
    return NOT_JOINED;
  }
  return `The link closed with code ${close.code}${close.reason ? `: ${close.reason}` : ""}`;
}

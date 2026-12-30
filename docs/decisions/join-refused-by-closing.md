# The host refuses a join by closing the connection

The link server accepts every connection that names a player. Once it is open, the host's thread asks the Seat Authority
whether the phone may join; if not, the server closes the connection with a code of its own (`JOIN_REFUSED_CLOSE_CODE`)
and hands on nothing that arrived on it.

## Why

- **No thread waits for another.** The WebSocket library's threads only hand over what arrived, so the order in which
  the host stops its parts cannot cause a deadlock.
- **Joins, starts and closes are handled in order on one thread**, the host's. An early start needs no assumption about
  when the library opens a connection it accepted.
- **The page learns that the host refused.** A browser hides why a connection did not open, but not the code it was
  closed with.

## Consequences

- A refused phone is connected for a moment, so its page may show that before "Not joined".
- If two phones take one seat at almost the same moment, the refused one can get the clock connection, as that names
  only the player. The seated phone is then not probed, which affects only the log.

## Rejected

- Refusing the connection before it opens, with the library's thread waiting for the host's answer: it deadlocks if the
  host's thread ever stops before the link server or waits for the library, which only a comment could prevent.
- A lock around the seats, so that the library's thread can ask itself: the check for a start and the start would have
  to share the lock, held while the host calls the composition and the links.

Revisit if a refused phone must never see an open connection.

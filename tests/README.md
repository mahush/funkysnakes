# Test structure

Each level of tests answers a question of its own. For Orbital Orders they build on one idea: the **Domain Application is
the reference**. Its own tests show that it plays the intended game; every realization is then given the same inputs and
has to play the same game.

```mermaid
flowchart TB
  O["Owner tests<br/>one rule at a time"] --> D["Domain Application tests<br/>whole games, no platform"]
  P["Platform tests<br/>host, phone, links, timers"] --> L["Loopback realization<br/>simulated time"]
  P --> W["WebSocket realization<br/>real time"]
  D -->|is the reference| C{"same inputs,<br/>same game?"}
  L --> C
  W --> C
```

| Level | Question it answers | Time | Executable |
|---|---|---|---|
| Owner: one Authority or Policy | Is this rule right? | none, passed in as values | `test_snake` |
| Domain Application | Do the rules together make the intended game? | simulated | `test_snake` |
| Platform: the parts realizations are built from, also wired directly for whole games | Does each part do its job? | simulated; real for timers and sockets | `test_snake`; `test_orbital_real_time` for what needs sockets; `test_orbital_json_phone` for the phone as WebAssembly; `npm test` in `web/orbital_phone` for the phone page around it |
| Conformance in simulated time | Does a distributed game agree with the reference under any timing it may meet? | simulated | `test_orbital_conformance` |
| Conformance in real time | Is the realization wired up correctly, with real clocks and sockets? | real | `test_orbital_real_time` |

If several levels fail, start with the topmost one in the table: conformance relies on all the levels above it.

The comparison has tests of its own in `test_snake`; both conformance executables also check that it reveals faults made
on purpose. The classic snake has the first two levels and tests of its actors, also in `test_snake`; it has no second
realization to compare.

## Where the details are

- How to build and run the tests: [README](../README.md#build-and-run)
- What is compared, when, and what is set aside: [`comparison.hpp`](../realizations/orbital_conformance/comparison.hpp)
- How time and links are simulated: [loopback realization](../realizations/orbital_loopback/README.md)
- How a game is played and recorded in real time:
  [`real_time_run.hpp`](../realizations/orbital_websocket/real_time_run.hpp)
- The tests of one owner, read from the code: the `tests` query of the [ESA model](../tools/esa_model/README.md)

## Keeping this page current

It changes only when a level, a realization or a test executable is added or removed. Single tests, their number and how
long they take don't belong here.

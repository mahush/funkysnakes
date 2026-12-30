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
| Platform: the parts realizations are built from, also wired directly for whole games | Does each part do its job? | simulated; real for timers and sockets | `test_snake`; `test_orbital_websocket` for what needs sockets; `test_orbital_json_phone` for the phone as WebAssembly; `npm test` in `web/orbital_phone` for the phone page around it |
| Conformance in simulated time | Does a distributed game agree with the reference under any timing it may meet? | simulated | `test_orbital_conformance` |
| Conformance in real time | Is the realization wired up correctly, with real clocks and sockets? | real | `test_orbital_real_time` |

If several levels fail, start with the topmost one in the table: conformance relies on all the levels above it.

The comparison has tests of its own in `test_snake`; both conformance executables also check that it reveals faults made
on purpose. The classic snake has the first two levels and tests of its actors, also in `test_snake`; it has no second
realization to compare.

## Executables and how to run them

| Executable | What it holds | Built | Run with |
|---|---|---|---|
| `test_snake` | Owner, Domain Application and platform tests that need no sockets, the comparison's own tests, the classic snake's actors | always | `tools/build --test -LE simulated_conformance`, with the other fast tests |
| `test_orbital_conformance` | Conformance in simulated time, labelled `simulated_conformance` | always | `tools/build --test -L simulated_conformance` |
| `test_orbital_websocket` | Platform tests over sockets of this machine: the WebSocket host and its page, the test phone, the link client | with `-DSNAKE_BUILD_WEBSOCKET=ON` | `tools/build --test -LE simulated_conformance`, with the other fast tests |
| `test_orbital_real_time` | Conformance in real time, labelled `real_time_conformance`; one test at a time, on an otherwise idle machine | with `-DSNAKE_BUILD_WEBSOCKET=ON` | `tools/build --test -L real_time_conformance` |
| `test_orbital_json_phone` | The phone as WebAssembly, with the tests of its JavaScript bindings, in Node | in `build/wasm`: `tools/build --phone-page`, then `cmake --build build/wasm --target test_orbital_json_phone` | `ctest --test-dir build/wasm` |
| `npm test` in `web/orbital_phone` | The phone page, on its TypeScript as it is | after `npm ci` there | `npm test`, and `npm run check` for the types |

`tools/build --test` runs every executable of `build/` but the real-time runs, and the ESA model's unittests, labelled
`esa_model`. The options after `--test` go to ctest, so `-R <regex>` selects tests by name.

## Where the details are

- How to build and run the tests: [README](../README.md#build-and-run)
- What is compared, when, and what is set aside: [`comparison.hpp`](../realizations/orbital_conformance/comparison.hpp)
- How time and links are simulated: [loopback realization](../realizations/orbital_loopback/README.md)
- How a game is played and recorded in real time:
  [`real_time_run.hpp`](../realizations/orbital_websocket/real_time_run.hpp)
- The tests of one owner, read from the code: the `tests` query of the [ESA model](../tools/esa_model/README.md)

## Keeping this page current

It changes only when a level, a realization or a test executable is added or removed, or when the way to build or
run an executable changes. Single tests, their number and how long they take don't belong here.

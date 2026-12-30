# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build and Development Commands

### Build
```bash
tools/build                  # Build everything in parallel
tools/build orbital_snake    # Build only the given targets
tools/build --test           # Build everything, then run the tests; see Testing
tools/build --phone-page     # Build only the page orbital_host serves, with the WebAssembly phone

# Configure by hand for other options, then build with tools/build
cmake -S . -B build -DCMAKE_RULE_MESSAGES=OFF -DSNAKE_BUILD_WEBSOCKET=ON
cmake -S . -B build -DCMAKE_RULE_MESSAGES=OFF -DCMAKE_CXX_COMPILER=g++-16
```

**Build and run tests through `tools/build`:** its exit status and its one-line result tell a failed build, and it runs
the tests only on binaries it just built. The whole log is in `build/last-build.log`. The script decides how tests run,
ctest and the labels in `CMakeLists.txt` decide which: `docs/decisions/test-runs-through-ctest.md`.

**In Claude sessions a pipe fails if any command in it fails**, as `.claude/settings.json` sets `pipefail` for every
Bash command; so `tools/build | tail` still tells a failed build. Two harmless cases fail a pipe, too: `grep` without a
match (1), and a command that `head` cuts off (141).

**Configure a new worktree before editing C++ code in it**, with `tools/build` or a configure by hand: clangd reads
`build/compile_commands.json` of the tree it is in, and without one it takes the main checkout's and reports false
errors on every file new in the worktree. Until a configure after adding it to `CMakeLists.txt`, a new file gets the
flags of the file with the closest name, which may lack an include path it needs. To save the downloads, reuse only the
main checkout's dependency sources, with `-DFETCHCONTENT_SOURCE_DIR_<DEP>=<main checkout>/build/_deps/<dep>-src` per
dependency; leave `FETCHCONTENT_BASE_DIR` at its default, as sharing the main build's overwrites its dependency builds.

### Run
```bash
./build/snake_actors      # Run main application
./build/orbital_domain_runner  # Print Orbital Orders domain traces
./build/orbital_loopback_runner [seed] [on-time|jitter|late|ahead]  # Compare a simulated loopback game with the Domain Application
./build/orbital_snake     # Play Orbital Orders in the terminal
./build/orbital_host --interface <name> [--port <port>] [--page <directory>] [--log <file>]  # Host a game for phones on the LAN (SNAKE_BUILD_WEBSOCKET)
```

### Testing
```bash
# The options after --test go to ctest
tools/build --test -LE simulated_conformance  # The fast tests (seconds)
tools/build --test                            # Those and the conformance runs in simulated time (slow)
tools/build --test -R TestName                # Only the tests whose name matches the regex
tools/build --test -L esa_model               # Only the tests with the label, here the ESA model's unittests
tools/build --test -L real_time_conformance   # The conformance runs in real time (SNAKE_BUILD_WEBSOCKET, idle machine)

# One process with the full output of every test, after tools/build test_snake
GTEST_BRIEF=0 ./build/test_snake --gtest_filter='TestName.*'
```

- `tests/README.md` shows the levels of tests and the question each answers, which executable holds them and how to
  run each, and says when to update it.
- `test_snake` holds every test except the conformance runs, the socket tests of `test_orbital_websocket` and the
  WebAssembly phone's. Run the fast tests, which include it, after each change.
- `test_orbital_conformance` plays whole Orbital games in simulated time and compares them with the Domain Application.
  Run it only when a change touches Orbital code (`semantic_artifacts/**/orbital/`, `realizations/`) and before a PR,
  with `tools/build --test`; CI runs both executables.
- `test_orbital_websocket` tests the host, the test phone and the link client of the WebSocket realization over sockets
  of this machine (about 3 s); `test_orbital_real_time` plays scripted Orbital games in real time over WebSocket and
  compares them with the Domain Application (about 20 s). Both are built only with `-DSNAKE_BUILD_WEBSOCKET=ON`, which
  downloads three more libraries. Run them when a change touches `realizations/orbital_websocket/` or
  `realizations/orbital_placements/` and before such a PR, `test_orbital_real_time` with
  `tools/build --test -L real_time_conformance` and nothing else running: a busy machine makes the games late, which fails the
  test. It prints how late they were.
- `test_orbital_json_phone` runs the JSON phone's tests as WebAssembly in Node, beside the tests of its JavaScript
  bindings; CI runs them. When a change touches `realizations/orbital_websocket/json_phone*` or the phone composition,
  run `tools/build --phone-page`, `cmake --build build/wasm --target test_orbital_json_phone` and
  `ctest --test-dir build/wasm`.
- The phone page's tests run in Node, on its TypeScript as it is: `npm test` in `web/orbital_phone` (after `npm ci`),
  with `npm run check` for the types. Run them when a change touches `web/orbital_phone/`.
- Run `tools/build --phone-page` before opening the phone page in a browser: `orbital_host` serves the page and the
  WebAssembly phone as they were last built.
- Claude sessions get `GTEST_BRIEF=1` from `.claude/settings.json`: an executable run directly prints the summary and
  failures only. If it stops without a failure report, run it through `tools/build --test`, which names a crashed test.

### Code Quality
```bash
# Generate compile_commands.json for clangd (automatic with current CMakeLists.txt)
cmake -S . -B build

# Format every tracked C++ file (uses .clang-format); CI checks it with clang-format 23.1.8, as other versions differ
git ls-files '*.cpp' '*.hpp' | xargs clang-format -i

# Lint with the clang-tidy of LLVM 23 (uses .clang-tidy), on what tools/build compiled
tools/lint                   # Every tracked source of src/, semantic_artifacts/ and realizations/
tools/lint src/logger.cpp    # Only the given files
```

Lint the files a change touches before committing it; CI lints the same files. `tools/lint` prints one line per finding
and a count per check; the whole clang-tidy output is in `build/last-lint.log`.

### ESA model
```bash
# Once, after a CMake configure with -DSNAKE_BUILD_WEBSOCKET=ON, which puts every realization into the model
python3 -m venv tools/esa_model/.venv
tools/esa_model/.venv/bin/pip install -r tools/esa_model/requirements.txt

tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py context <semantic-artifact>  # other queries: see below
tools/build --test -L esa_model  # its tests (fast), skipped without the virtual environment
```

- **Use it to choose what to read, then read that code.** Names and signatures are no evidence for what the code does.

  | To find | Query |
  |---|---|
  | the owner of a concern | `semantic-artifacts`, then `context` |
  | the case that shows a behavior | `tests <semantic-artifact>` |
  | the function that decides | `calltree <semantic-artifact or function>`, one level at a time |
  | who a change to an owner may affect | `deps <semantic-artifact> --reverse`, realizations and front ends included; grep for uses of its types |

- Read directly instead: a small policy, and the code you change or review. Uses of a type or field: grep or LSP.
- Details and limits: `tools/esa_model/README.md`.
- Run its tests when a change touches `tools/esa_model/` or an `@esa role` declaration.

## Exploration spans

Trace code exploration as spans in your visible text. One span covers one question you search or read code to answer,
including follow-up searches and subagents you delegate it to. Understanding code before you change it is exploration;
reopening lines you already understand to edit them is not. In a review, the changed code needs no span, but reading
around it does.

- **Begin** in the message that makes the first search or read:
  `SPAN begin e1 | goal: <the question the code must answer> | for: <the decision or change that depends on it>`
- **End**, answered or not, when you move on: at the latest before your next edit or the end of your turn:
  `SPAN end e1 | outcome: satisfied / partial / unsatisfied | open: <parts of the goal still open, or none> | friction: <what was hard to find or took extra searches, or none>`

IDs count up within the session. `satisfied` means that code you read answers the whole goal.

## Session log

Log these moments in your visible text as they happen, before your next action. Write `unknown` where you would
have to guess.

- **Decision**, for every choice a later reader of the code or plan would ask "why?" about:
  `LOG decision | chose: … | rejected: <option: why>; … | because: … | revisit if: …`
- **Correction**, for every user message that corrects your work or an assumption:
  `LOG correction | wrong: … | root cause: missing rule / broken rule / missed context / misread request / wrong reasoning / changed requirement | prevented by: <rule, file or check>`
- **Dead end**, for every approach you abandon after editing or running code for it:
  `LOG dead end | tried: … | evidence: <error, test or measurement> | retry if: …`

Before your final message, check that every correction and dead end in this turn has its line.

## Homes of Knowledge

What code can't say has one home outside it:

| Knowledge | Home |
|---|---|
| why the product behaves as it does; that a value is provisional, and why it was chosen | `docs/product.md` |
| why it is structured or realized as it is, with rejected alternatives and measurements | `docs/decisions/<topic>.md`, one decision per file |
| why classic snake's owners are cut as they are, and its behaviors pinned until their rule is decided | `docs/esa_classic_game.md` |
| what a term means | `GLOSSARY.md`, through the `glossary` skill |
| something to do: a question to decide, a defect to fix | the Todoist project *Funkysnakes*, as a task |
| why a change was made | its PR description; a reason that still holds after the merge goes to one of the files in `docs/` |

Create a missing file with its first entry. Record only reasons the developer gave or approved.

## Skills

Conventions live in skills that are loaded on demand. Before implementing or reviewing code, load every skill that
matches the work; several usually apply. For pure exploration, load only `esa-explore` and `glossary`; for unrelated
work, none.

| Skill | Load before |
|---|---|
| `cpp-style` | writing, changing or reviewing any C++ code |
| `functional-programming` | writing, changing or reviewing any code |
| `unit-tests` | writing, changing or reviewing tests in `tests/` |
| `actor-patterns` | actors and messages of the classic snake (`include/snake`, `src/`) |
| `glossary` | understanding a project term or concept, naming a new one, or changing `GLOSSARY.md` |
| `esa-explore` | needing to know what the game or a semantic artifact decides, or where a change to it would reach, also while planning, changing or reviewing code, before any search across the repository, even for one identifier |
| `esa` | any ESA or Orbital design, plan, review or classification (`semantic_artifacts/`, `realizations/`), at the start of the session |
| `esa-comments` | writing, changing or reviewing code in `semantic_artifacts/` or `realizations/` |
| `naming-rule-set` (user level) | choosing or reviewing names; run its naming pass before every commit |
| `stratified-design` (user level) | deciding where behavior belongs, what to extract or what an interface hides, in any code including `tools/`, and reviewing that structure |

To check a change against all of these at once, run the `convention-reviewer` agent at most once per PR, after the
author accepted the result, and ask first: it starts cold and is expensive. Until then, check the diff against the
skills already loaded.

## Commits and History

- **Commit message: one line only**: a lowercase imperative headline, no body, e.g.
  `keep stdout of classic snake blocking while reading keys`.
- **No attribution in commits**: no `Co-Authored-By` or other Claude signature in commit messages; PR descriptions
  may carry it.
- **Small, fine-grained commits**, each one buildable; a bug fix gets its own commit.
- **Push only on explicit request**: commit locally and do not push, not even at the end of a task.
- **History rewrites** of unpushed work (fixups, rewording) are welcome so intermediate states vanish. Force-push only
  on explicit request, and then with `--force-with-lease`.

## Dependencies

- **Standalone Asio 1.30.2**: Auto-downloaded via CMake FetchContent
- **FTXUI 7.0.3**: Auto-downloaded via CMake FetchContent, terminal UI of `orbital_snake` and `orbital_host`
- **nlohmann/json 3.12.0**: Auto-downloaded via CMake FetchContent, JSON messages of the Orbital WebSocket realization
- **Crow 1.3.5**, **QR Code generator 1.8.0** (Nayuki) and **IXWebSocket 13.0.0**: Auto-downloaded via CMake
  FetchContent with `SNAKE_BUILD_WEBSOCKET` only; WebSocket server and QR code of the Orbital host, and WebSocket client
  of its C++ test phone
- **GoogleTest 1.15.2**: Auto-downloaded for tests (optional)
- **Emscripten**: Installed separately, builds the Orbital phone as WebAssembly (optional; build command in the README)
- **TypeScript 7.1.2**: Installed by npm in `web/orbital_phone`, compiles the Orbital phone page (optional; needs Node.js)
- **C++17**: Required (tested with GCC 16 and Clang 23)
- **CMake 3.12+**: Build system

## CI/CD

Every PR and every push to `main` builds and tests with each compiler listed in `.github/workflows/ci.yml`, with
warnings as errors. A branch without a PR is not tested. The real-time test has a job of its own there, with the newest
GCC and Clang; so have the phone page's TypeScript (`phone-page`) and `tools/lint` (`lint`).

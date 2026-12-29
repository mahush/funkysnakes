# funkysnakes

**The reference implementation for the pragmatic system-design ideas developed on [funkyposts.dev](https://funkyposts.dev).**

This project shows how *reducing interaction complexity* makes a C++ system easier to reason about, test, and evolve. It demonstrates these ideas in a small but complete two-player Snake game, using functional techniques — explicit state, isolated side effects, and actor-based boundaries — as practical tools rather than goals.

The central idea, from the blog: **software complexity is largely driven by the interactions between components** — not the components themselves. Tight coupling, hard-to-test logic, and rigid architectures come from the number and nature of those interactions. This repository demonstrates how to reduce and clarify them, applied pragmatically in modern C++.

The blog explains *why* these techniques work; this repository shows *how* they fit together in one working application. It is meant to be read alongside the articles, not just played: it prioritizes clarity of design over minimizing files or abstractions.

**[Build and run](#build-and-run)** · **[Explore the architecture](#architecture)** · **[Read the series](#reading-order)**

![funkysnakes — two snakes on a terminal board with a live scoreboard](docs/screenshot.png)

## Who is this for?

Experienced C++ developers working in object-oriented codebases who are running into:

- difficult testing
- increasing coupling
- growing architectural rigidity
- concurrency complexity

…and want practical, incremental improvements without rewriting everything. The emphasis is on bridges from familiar OOP habits to better system design, not a paradigm switch.

## Why this design?

As software systems grow, interactions between state, I/O, concurrency, and business logic become increasingly difficult to understand and change. This project demonstrates practical ways to reduce those interactions while remaining idiomatic modern C++. The outcomes:

- game rules become **independent from rendering and input** — the core interacts with nothing external
- every **state transition becomes visible** at the call site instead of hidden inside objects
- **domain invariants have one owner** — fewer places can influence a given rule
- **effects become explicit** — the interaction between logic and the outside world is data, not a hidden call
- **concurrency boundaries become explicit** — direct access to shared mutable state is replaced by message passing
- the **core becomes testable in isolation** — no rendering, input, or timers required

## Reading order

The accompanying series develops these ideas in the order it was published:

1. [Bridging Object-Oriented and Functional Thinking in Modern C++](https://funkyposts.dev/posts/bridging-object-oriented-and-functional-thinking-in-modern-cpp)
2. [Handling Side Effects in Modern C++: Interfacing Pure Functions with Our Imperative World](https://funkyposts.dev/posts/handling-side-effects-in-modern-cpp-designing-systems-around-pure-functions)
3. [When One Shell Isn't Enough: Scaling the Pattern with Actors in C++](https://funkyposts.dev/posts/when-one-shell-isnt-enough-scaling-the-functional-core-imperative-shell-pattern-with-actors-in-cpp)
4. [Mastering State in Modern C++: Making It Explicit](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-explicit)
5. [Mastering State in Modern C++: Making It Encapsulated](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-encapsulated)
6. [Mastering State in Modern C++: Making It Protected](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-protected)
7. [Effects in Modern C++: Making Them Explicit](https://funkyposts.dev/posts/effects-in-modern-cpp-making-them-explicit)

The [Problem → technique → code](#problem--technique--code) table below links each interaction problem to the technique that addresses it, the post that develops it, and the code that implements it.

## Architecture

The **functional core–imperative shell** pattern is the backbone here — but as *one* technique for reducing interaction complexity, not an end in itself. Each part below is presented through the same lens: how does it reduce or clarify the interactions between logic, state, effects, and concurrency?

### Functional core

Pure functions eliminate unnecessary interactions with external state: the core depends only on its inputs. Advancing the game one tick is a value-in, value-out transformation — no I/O, no shared state. A tick composes small functions, each focused on one part of the state:

```cpp
auto tick_pipeline_fn = makePipe(
    over_steering_authority_state(steering_authority::tryConsumeNext),
    over_snakes_viewing_board_and_food(moveSnakes),
    over_snakes_and_events(handleCollisions),
    when<0>(isBiteDropFoodMode, over_food(dropSegmentsAsFood)),
    over_food_and_events_viewing_snakes(handleFoodEating),
    over_scores_viewing_events(scoreEvents),  // score changes as the Scoring Policy decides
    over_food_viewing_board_and_snakes(bindFront(replenishFood, random_int_fn, MIN_FOOD_COUNT)),
    when(shouldRepositionFood,
         over_food_viewing_board_and_snakes(bindFront(repositionRandomFood, random_int_fn))),
    clearRepositionFlag);

state = tick_pipeline_fn(state);  // pure: next state computed from the current state
```

Each `over_*` adapter is a lens that focuses one operation on part of the arena state; `when(...)` runs a stage conditionally. The whole tick stays a single pure function from state to state. The pipeline lives in [`classic_arena_authority.cpp`](semantic_artifacts/src/domain/classic/classic_arena_authority.cpp), the single owner of the arena step — see [`docs/esa_classic_game.md`](docs/esa_classic_game.md) for the ownership map.

> **Why is game logic written this way?**
> [Bridging Object-Oriented and Functional Thinking](https://funkyposts.dev/posts/bridging-object-oriented-and-functional-thinking-in-modern-cpp) ·
> [Handling Side Effects](https://funkyposts.dev/posts/handling-side-effects-in-modern-cpp-designing-systems-around-pure-functions)

### Explicit and protected state

State is passed to pure functions and returned as new state, so every transition is visible at the call site. Where state carries invariants, a protected module reduces the number of places that can influence it to exactly one:

- [`snake_authority.hpp`](semantic_artifacts/include/domain/common/snake_authority.hpp) keeps a snake body a connected chain and stops dead snakes from moving.
- [`steering_authority.hpp`](semantic_artifacts/include/domain/classic/steering_authority.hpp) owns buffered inputs behind an opaque queue.

> **Why keep state explicit instead of hiding it in objects?**
> The *Mastering State* trilogy —
> [Explicit](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-explicit) ·
> [Encapsulated](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-encapsulated) ·
> [Protected](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-protected) —
> and [`architecture_concepts.md`](architecture_concepts.md) for the opaque-state module pattern.

### Explicit effects

Pure functions don't perform effects; they return them as data for the shell to interpret. The return type spells out both the next state and every effect that should follow it:

```cpp
// Pure core: returns next state plus the effects that should follow
std::tuple<GameState, RenderableStateMsg, std::optional<PlayerAliveStatesMsg>>
handleTick(GameState state, const GameTimerElapsedEvent& event);

// Shell: drains events, calls the core, dispatches the returned effects
processEventWithState(game_loop_timer_, game_state_, handleTick, effect_handler);
```

`processEventWithState` (via `with_effect_handling`) splits the returned tuple — element 0 becomes the new state, the rest are dispatched to the effect handler. Returning effects as data makes the interaction between the functional core and the shell explicit rather than implicit, and every observable effect shows up in the return type instead of being hidden in the body, so the core stays testable.

> **Why represent effects as values?**
> [Effects in Modern C++: Making Them Explicit](https://funkyposts.dev/posts/effects-in-modern-cpp-making-them-explicit)

### Imperative shell: the actor system

All side effects — input, rendering, timing, message passing — live in actors. Each runs on its own Asio strand, isolating actor state and avoiding manual locking:

| Actor | Responsibility |
|-------|----------------|
| `GameEngineActor` | drives the functional core and dispatches its declared effects |
| `GameManagerActor` | game lifecycle and timers |
| `RendererActor` | draws game state to the console |
| `InputActor` | reads the keyboard |

Actors reduce interaction complexity by replacing direct shared-state coordination with explicit message boundaries: instead of one shell handling every effect, the system is partitioned into isolated core–shell pairs that evolve independently.

> **Why actors instead of mutexes and shared state?**
> [When One Shell Isn't Enough: Scaling the Pattern with Actors in C++](https://funkyposts.dev/posts/when-one-shell-isnt-enough-scaling-the-functional-core-imperative-shell-pattern-with-actors-in-cpp)

## Project structure

The semantic artifacts of classic snake (its Authorities, Policies, boundary and Domain Application) live under `semantic_artifacts/include/domain/classic/` and `semantic_artifacts/src/domain/classic/` and are included as `domain/classic/...`. Semantic building blocks shared between game variants (the Snake Authority, rule helpers, vocabulary) live under `semantic_artifacts/{include,src}/domain/common/` and are included as `domain/common/...`. Everything else sits flat under `include/snake/` and `src/`. Grouping the files by architectural responsibility is a *logical view* of the code:

```
Semantic artifacts     (semantic_artifacts/{include,src}/domain/classic/ — classic snake's meaning)
  classic_arena_authority.*  owner of the arena step and its sequencing
  classic_game_lifecycle_authority.*  owner of pause, level, conclusion and cadences
  difficulty_policy.hpp    level → step interval
  scoring_policy.*         what arena events are worth
  classic_arena_events.hpp  what happened in a classic arena step
  game_boundary.hpp        the game's external interactions
  classic_game_domain_application.*  the whole game without actors (reference)
  steering_authority.*     encapsulated state module: buffered inputs

Shared semantic blocks (semantic_artifacts/{include,src}/domain/common/ — used by the game variants)
  snake_authority.*        protected state module: snake bodies
  game_logic.*             rules, movement, collisions, food (reported as events)
  snake_predicates.*       collision checks between snake bodies
  game_types.hpp, game_primitives.hpp, players.hpp  arena vocabulary
  random_source.hpp        random source type (the source itself is an external fact)
  arena_events.hpp         events the shared arena rules report

Functional core        (pure logic — no I/O, no shared state)
  game_state_lenses.hpp    focus arena transitions on GameState
  game_state_views.hpp     read-only extractors over arena state
  generic_lens.hpp         reusable lens machinery
  state_with_effect.hpp    core → shell effect descriptions
  process_helpers.hpp      effect-handling decorators

Imperative shell       (side effects — the only place I/O happens)
  renderer_actor.*         console rendering
  input_actor.*            keyboard input
  stdin_reader.*           raw terminal reading

Coordination           (lifecycle, timing, messaging)
  game_engine_actor.*      drives the core each tick
  game_manager_actor.*     game lifecycle and timers
  game_messages.hpp        message + GameState definitions
  control_messages.hpp     join / leave / start / summary
```

## Problem → technique → code

Each interaction problem, the design technique that reduces it, the post that develops it, and the code that implements it:

| Problem | Technique (post) | Implementation |
|---------|------------------|----------------|
| Hidden dependencies on external state | Pure functions — [Handling Side Effects](https://funkyposts.dev/posts/handling-side-effects-in-modern-cpp-designing-systems-around-pure-functions) | [`game_logic.hpp`](semantic_artifacts/include/domain/common/game_logic.hpp) / [`game_logic.cpp`](semantic_artifacts/src/domain/common/game_logic.cpp) |
| State changes scattered and implicit | Explicit state — [Mastering State: Making It Explicit](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-explicit) | `GameState` in [`game_messages.hpp`](include/snake/game_messages.hpp) |
| Updates to nested state tangle callers | Lenses & views — [Mastering State: Making It Explicit](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-explicit) | [`game_state_lenses.hpp`](include/snake/game_state_lenses.hpp), [`game_state_views.hpp`](include/snake/game_state_views.hpp), [`generic_lens.hpp`](include/snake/generic_lens.hpp) |
| Implementation details leak across modules | Encapsulated state module — [Mastering State: Making It Encapsulated](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-encapsulated) | [`steering_authority.hpp`](semantic_artifacts/include/domain/classic/steering_authority.hpp) |
| Invariants influenced from many places | Protected state module — [Mastering State: Making It Protected](https://funkyposts.dev/posts/mastering-state-in-modern-cpp-making-it-protected) | [`snake_authority.hpp`](semantic_artifacts/include/domain/common/snake_authority.hpp) |
| Effects hidden inside function bodies | Effects as data — [Effects: Making Them Explicit](https://funkyposts.dev/posts/effects-in-modern-cpp-making-them-explicit) | [`state_with_effect.hpp`](include/snake/state_with_effect.hpp) |
| Effect handling tangled with logic | Effect interpreter — [Effects: Making Them Explicit](https://funkyposts.dev/posts/effects-in-modern-cpp-making-them-explicit) | [`process_helpers.hpp`](include/snake/process_helpers.hpp) |
| Shared mutable coordination across threads | Actors / message boundaries — [When One Shell Isn't Enough](https://funkyposts.dev/posts/when-one-shell-isnt-enough-scaling-the-functional-core-imperative-shell-pattern-with-actors-in-cpp) | `GameEngineActor` in [`game_engine_actor.hpp`](include/snake/game_engine_actor.hpp) |

Built on two supporting libraries: [funkyactors](https://github.com/mahush/funkyactors) (the actor framework) and [funkypipes](https://github.com/mahush/funkypipes) (the function-pipeline library behind `makePipe`).

## Game features

- **Two-player local multiplayer** (Player A: WASD, Player B: arrow keys)
- **Progressive difficulty**: the game speeds up with each level
- **Collision detection**: snakes can bite each other's tails
- **Score system**: points for eating food, penalties for collisions
- **Food mechanics**: random spawning and periodic repositioning
- **Clean terminal UI**: box-drawing characters with real-time updates

## Build and run

```bash
# Build
cmake -S . -B build
cmake --build build

# Run the game
./build/snake_actors

# Play Orbital Orders in the terminal (two players on one keyboard)
#   Enter the id shown on a food to order your snake there
#   Player A: the digits 1 to 0
#   Player B: the letters q to p, each for the digit above it
#   n starts a new game, Esc quits
./build/orbital_snake

# Print traces of the Orbital Orders domain histories (no platform needed)
./build/orbital_domain_runner

# Play one Orbital Orders game over the loopback realization (host and two phones) in simulated time and compare it
# with the Domain Application; [seed] [on-time|jitter|late|ahead]; overview: realizations/orbital_loopback/README.md
./build/orbital_loopback_runner 1 jitter

# Build and run tests: the quick ones, or also whole Orbital Orders games in simulated time
tools/build --test -LE simulated_conformance
tools/build --test

# Test the parts of the WebSocket realization over sockets of this machine, then play Orbital Orders games over
# WebSocket in real time, a host and two test phones on this machine, and compare them with the Domain Application
# (about 20 s; optional, as it downloads three more libraries)
cmake -S . -B build -DSNAKE_BUILD_WEBSOCKET=ON
cmake --build build --target test_orbital_websocket test_orbital_real_time
./build/test_orbital_websocket
./build/test_orbital_real_time

# Build the Orbital Orders phone as a WebAssembly module for the browser (optional, needs Emscripten)
emcmake cmake -S . -B build/wasm -DCMAKE_BUILD_TYPE=Release -DSNAKE_BUILD_TESTS=OFF
cmake --build build/wasm --target orbital_phone

# Host one Orbital Orders game for phones on the LAN (needs -DSNAKE_BUILD_WEBSOCKET=ON and the WebAssembly phone):
# serves the phone page from [--page <directory>] at the address of the network interface --interface <name> on
# [--port <port>] (8080) and shows the game in the terminal: before it the page's address as a QR code and who has joined, then the board, the uplink
# and the players' panels as orbital_snake draws them, and after the conclusion the final board until Esc; no key controls the game. It logs to [--log <file>]
# (orbital_host.log), whose path it shows, the phones, the start and the conclusion, every step it ran 10 ms late or
# more, and every 2 s how far each phone's reading of the host game clock is off, as the page's answers to its clock
# probes show, and the WebSocket library's warnings. A start before both seats are taken is ignored. Esc or Ctrl-C
# ends it, a second Ctrl-C at once.
# Follow the log with tail -f orbital_host.log in another terminal. On the page in web/orbital_phone a player joins as
# Player A or Player B, starts the game and orders food by the id the shared screen shows; it shows what happens on the
# link as text, and downloads the player's recorded inputs.
# Its TypeScript is compiled with tsc (needs Node.js and npm).
cmake --build build --target orbital_host
cp build/wasm/orbital_phone.mjs build/wasm/orbital_phone.wasm web/orbital_phone/
(cd web/orbital_phone && npm ci && npm run build)  # its tests: npm run check && npm test
./build/orbital_host  # lists the network interfaces
./build/orbital_host --interface en0 --page web/orbital_phone  # lo0 or lo for this machine only
```

What the levels of tests are for and how they build on each other: [tests/README.md](tests/README.md).

## Dependencies

- **CMake 3.12+**
- **C++17 compiler** (tested with GCC 16 and Clang 23)
- **funkyactors** — actor framework, auto-downloaded via FetchContent from [github.com/mahush/funkyactors](https://github.com/mahush/funkyactors)
- **funkypipes** — function-pipeline library, auto-downloaded via FetchContent from [github.com/mahush/funkypipes](https://github.com/mahush/funkypipes)
- **FTXUI 7.0.3** — terminal UI of `orbital_snake` and `orbital_host`, auto-downloaded via FetchContent from [github.com/ArthurSonzogni/FTXUI](https://github.com/ArthurSonzogni/FTXUI)
- **nlohmann/json 3.12.0** — JSON messages of the Orbital WebSocket realization, auto-downloaded via FetchContent from [github.com/nlohmann/json](https://github.com/nlohmann/json)
- **Crow 1.3.5** — WebSocket server of the Orbital host (optional, with `SNAKE_BUILD_WEBSOCKET`), auto-downloaded via FetchContent from [github.com/CrowCpp/Crow](https://github.com/CrowCpp/Crow)
- **QR Code generator 1.8.0** (Nayuki) — QR code of the page's address on the Orbital host's screen (optional, with `SNAKE_BUILD_WEBSOCKET`), auto-downloaded via FetchContent from [github.com/nayuki/QR-Code-generator](https://github.com/nayuki/QR-Code-generator)
- **IXWebSocket 13.0.0** — WebSocket client of the C++ test phone (optional, with `SNAKE_BUILD_WEBSOCKET`), auto-downloaded via FetchContent from [github.com/machinezone/IXWebSocket](https://github.com/machinezone/IXWebSocket)
- **Standalone Asio 1.30.2** (bundled with funkyactors)
- **Emscripten** (optional, for the WebAssembly phone, tested with 7.0.5; not downloaded)
- **TypeScript 7.1.2** (optional, for the phone page, installed by npm in `web/orbital_phone`; needs Node.js, tested with 26)
- **GoogleTest 1.15.2** (optional, for tests, auto-downloaded)

## Development

This project was developed with the assistance of AI tools for code generation, refactoring, and documentation.

## License

See the [LICENSE](LICENSE) file.

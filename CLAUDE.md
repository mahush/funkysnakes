# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Build and Development Commands

### Build
```bash
# Standard build
cmake -S . -B build
cmake --build build

# With specific compiler
cmake -S . -B build -DCMAKE_CXX_COMPILER=g++-13
cmake --build build
```

### Run
```bash
./build/snake_actors      # Run main application
./build/test_snake        # Run tests
./build/orbital_domain_runner  # Print Orbital Orders domain traces
./build/orbital_loopback_runner [seed] [on-time|jitter|late|ahead]  # Compare a simulated loopback game with the Domain Application
./build/orbital_snake     # Play Orbital Orders in the terminal
```

### Testing
```bash
# Build with tests enabled (default)
cmake -S . -B build -DSNAKE_BUILD_TESTS=ON
cmake --build build
./build/test_snake

# Run specific test
./build/test_snake --gtest_filter=TestName.*
```

### Code Quality
```bash
# Generate compile_commands.json (automatic with current CMakeLists.txt)
cmake -S . -B build
# Symlink already exists: compile_commands.json -> build/compile_commands.json

# Format code (uses .clang-format - Google style, 120 cols, strict one-per-line wrapping)
clang-format -i src/*.cpp include/**/*.hpp semantic_artifacts/src/{domain,platform}/**/*.cpp semantic_artifacts/include/{domain,platform}/**/*.hpp

# Lint (uses .clang-tidy)
clang-tidy src/*.cpp semantic_artifacts/src/{domain,platform}/**/*.cpp -- -I include -I semantic_artifacts/include
```

#### Mechanics Headers

Plumbing of a semantic artifact that introduces no domain decision (lens adapters, event-type conversion and
accumulation, counters, clearing transient fields) goes into a private `<module_name>_mechanics.hpp` next to the
module's `.cpp`, in namespace `<module>::mechanics`. The meaningful transition sequence, rules and guards stay in the
module's `.cpp`. Small or pure is not the criterion: a helper containing a meaningful choice stays in the `.cpp`.
When the state's fields are private, lenses over them are written inside the friended transition that composes
them; the mechanics header then holds only plumbing that needs no access to the state.

```
semantic_artifacts/src/domain/orbital/arena_authority.cpp            // step sequence, activation, completion rules
semantic_artifacts/src/domain/orbital/arena_authority_mechanics.hpp  // event conversion and accumulation
```

## Architecture Overview

### Actor-Based Message Passing System

This project implements a **typed actor model** using standalone Asio for thread-safe, message-based concurrency. The core architecture consists of:

1. **Topic-Based Pub/Sub** (`topic.hpp`, `subscription.hpp`, `publisher.hpp`)
   - Topics are typed message channels (`Topic<TMessage>`)
   - Publishers send messages via `Publisher<TMessage>::publish()`
   - Actors subscribe with `Subscription<TMessage>` and pull messages via `tryTakeMessage()`
   - Thread-safe: multiple actors can publish/subscribe concurrently
   - Uses weak_ptr for automatic cleanup of dead subscribers

2. **Actor Base Class** (`actor.hpp`)
   - CRTP-based `Actor<Derived>` provides factory pattern and subscription lifecycle
   - Each actor has an Asio strand for serialized execution (no explicit locking needed)
   - Factory method: `Actor<T>::create(io, ...)` ensures proper shared_ptr initialization
   - Subscriptions are deferred until after construction (enables `shared_from_this()`)
   - Helper methods: `create_sub()` and `create_pub()` for subscription/publisher creation

3. **Message Processing Flow**
   - Topics notify actors via `asio::post(strand, processInputs())`
   - Actors implement `processInputs()` to pull and process queued messages
   - Only notifies when queue transitions from empty→non-empty (avoids spam)
   - Pull-based model: actors control when to process messages

### Game Components

- **GameManager** (`game_manager.hpp/.cpp`): Coordinates game lifecycle, owns game timer, generates TickMsg messages
- **GameEngineActor** (`game_engine_actor.hpp/.cpp`): Core game engine, manages game state (board, snakes, food, scores)
- **Renderer** (`renderer.hpp/.cpp`): Subscribes to StateUpdate, renders game state to console
- **InputActor** (`input_actor.hpp/.cpp`): Reads keyboard input, publishes DirectionMsg messages

### Message Types

- **Control Messages** (`control_messages.hpp`): JoinRequest, LeaveRequest, StartGameMsg, GameSummaryMsg
- **Game Messages** (`game_messages.hpp`): TickMsg, DirectionMsg, StateUpdate, GameOverMsg, LevelChange

### Key Patterns

- **Factory Construction**: Always use `Actor<T>::create(io, ...)` instead of constructors directly
- **Strand Isolation**: Each actor runs on its own strand - no manual locking needed
- **Weak References**: Topics hold weak_ptr to actors for automatic cleanup
- **Deferred Initialization**: Subscriptions registered after construction to enable shared_from_this()
- **Pull-Based Processing**: Actors pull messages from subscriptions rather than push callbacks

## Important Implementation Notes

### Actor Creation
Always use the factory pattern for actors:
```cpp
// CORRECT
auto actor = MyActor::create(io, topic1, topic2);

// WRONG - constructor is protected
auto actor = std::make_shared<MyActor>(io, topic1, topic2);
```

### Message Processing Pattern
Actors process messages by pulling from subscriptions:
```cpp
void MyActor::processInputs() {
  while (auto msg = my_sub_->tryTakeMessage()) {
    handleMessage(*msg);
  }
}
```

### Topic Lifecycle
- Topics should be created first and shared among actors
- Use `TopicPtr<Msg>` (shared_ptr) to pass topics around
- Topics are thread-safe - safe to publish from any thread

### Subscription vs Publisher
- **Subscription**: Owned by actor (value or shared_ptr), used to pull messages
- **Publisher**: Lightweight wrapper, used to send messages to topic
- Create with `create_sub()` and `create_pub()` helpers in Actor base class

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
- **FTXUI 7.0.3**: Auto-downloaded via CMake FetchContent, terminal UI of `orbital_snake`
- **GoogleTest 1.15.2**: Auto-downloaded for tests (optional)
- **C++17**: Required (GCC 11+, Clang 14+)
- **CMake 3.12+**: Build system

## CI/CD

Automated builds on push/PR test against:
- GCC: 11, 12, 13, 14
- Clang: 14, 15, 16, 17, 18
- All with `-Werror` (warnings as errors)

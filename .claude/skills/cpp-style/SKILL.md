---
name: cpp-style
description: "C++ coding style of this repo: naming (casing, prefixes, _fn, make factories, template parameters), initialization, documentation comments, headers, class layout, type aliases, parameter passing, const, auto, internal linkage. Load before writing, changing or reviewing any C++ code here."
---

# C++ Coding Style

Style conventions for all C++ code in this repo. Names beyond casing and prefixes follow the user-level `naming-rule-set` skill.

## Naming Conventions

**Types** (classes, structs, enums, type aliases): `CamelCase`
```cpp
class GameEngineActor { };
struct Point { };
enum class Direction { UP, DOWN, LEFT, RIGHT };
using GameTimer = Timer<GameTimerElapsedEvent, GameTimerCommand>;
```

**Template Parameters**: `TCamelCase` - prefix with `T`, use descriptive names, append `Fn` for callables
```cpp
// Correct: template parameters prefixed with T
template <typename TTimer, typename TState, typename TProcessFn>
void processEventWithState(const std::shared_ptr<TTimer>& timer, TState& state, TProcessFn&& process_fn);

// Incorrect: no T prefix
template <typename State, typename TransformerFn>  // ❌
void applyToState(State& state, TransformerFn&& transformer_fn);
```

**Functions/Methods**: `camelCase`
```cpp
void processInputs();
Point getHead(const Snake& snake);
std::optional<Message> tryTakeMessage();
```

**Factory Functions**: prefix with `make` - functions whose purpose is to build a value or configuration from parameters,
test helpers included; name them after what they make, usually its type
```cpp
RoundSetup makeLanes(FoodItems food);
RandomIntGeneratorFn makeRandomIntGenerator();
OrderSubmitted makeOrderSubmitted(const PlayerId& player, int order, Point target, int submitted_at);  // not submittedBy
```
Authority construction transitions and Policy answers keep their domain names (`startRound`, `initial`,
`startLayout`); queries, transitions and Policy answers are not factories just because they return a value.

**Member Variables**: `snake_case_` - lowercase with trailing underscore
```cpp
class Actor {
  asio::strand<...> strand_;
  GameState game_state_;
  PublisherPtr<Msg> state_pub_;
};
```

**Local Variables & Parameters**: `snake_case` - lowercase, no trailing underscore
```cpp
void moveSnake(const Snake& snake, Direction new_dir) {
  Point next_pos = calculateNextPosition(snake.head, new_dir);
}
```

**Function-Valued Variables**: append `_fn` to every variable, parameter or member that holds a function, lambda, pipe or other callable
```cpp
State tick(const RandomIntGeneratorFn& random_int_fn, State state);
auto tick_pipeline_fn = makePipe(clearEvents, moveSnakes);
RandomIntGeneratorFn random_int_fn_;  // member: suffix before the trailing underscore
```
Avoid generic names like `handler`: name the callable after what it does, e.g. `process_fn`, `transformer_fn`, `mapper_fn`.
```cpp
template <typename TMsg, typename THandlerFn>
void processMessage(const Subscription<TMsg>& sub, THandlerFn&& handler);  // ❌ generic, and no _fn suffix
```

**Constants & Enum Values**: `SCREAMING_SNAKE_CASE`
```cpp
constexpr size_t MAX_QUEUE_SIZE = 2;
constexpr int MIN_FOOD_COUNT = 5;
inline constexpr const char* PLAYER_A = "Player A";

enum class Direction { UP, DOWN, LEFT, RIGHT };  // Enum values: all caps
```

**Namespaces**: `snake_case`
```cpp
namespace actor_core { }
namespace snake { }
```

**Files**: `snake_case.hpp` / `snake_case.cpp`
```
game_engine_actor.hpp
snake_operations.cpp
```

## Initialization

**Constructor Initializer Lists:** Always use curly braces `{}` for member initialization in constructor initializer lists. This prevents narrowing conversions.

**Variable Initialization:** For regular variable declarations, use assignment `=` or curly braces `{}`.

## Documentation

**Comment only what the code cannot say.** Humans and agents reason from the code; a comment that restates it is a
second home for the same statement, costs reading and can drift from the code without any build or test noticing.
Before writing a comment, try to say it in code: a name for the expression, function or value it explains. Keep a
comment only when it states:
- the role and one-line statement of a semantic artifact (its main doc comment, which `esa-explore` reads) and its
  relation to other owners;
- the contract a caller cannot read from the declaration: admitted inputs and preconditions, the meaning of unnamed
  outputs such as tuple elements, and the scope or unit of a value where its name and type leave it open;
- a reason from outside the code: a guarantee of another owner or the platform, why a case cannot occur or is
  harmless, why a non-obvious choice was made.

Leave out `@brief` lines that repeat a name, `@param`/`@return` lines that repeat a name and type, banners that
restate a layout, and descriptions of what a body visibly does.
```cpp
// Correct: the comment states what the declaration cannot
/**
 * @brief Learn that a player's order was transmitted
 *
 * Admitted input: transmissions of the round the steps belong to, in any order relative to the steps.
 *
 * @return Tuple of (updated chains, handovers counted now, change of the handover bonus banked per player)
 */

// Incorrect: the comment restates the code
// Without a completed predecessor, an activation hands over nothing  // ❌ above startWithoutPredecessor
```

Write the comments that stay in Doxygen style on public declarations (`/** ... */`, `@brief`, `@param`, `@return`)
and as `//` lines elsewhere.

**Describe the function's own contract**, not the context it is called in: callers change, and such references go
stale. Preconditions and admitted inputs are part of the contract and belong in the description; the reason a
caller invokes the function belongs in the caller's documentation.
```cpp
// Correct: what the function guarantees
/** @brief Cancel all pending orders; executing orders are left unchanged */

// Incorrect: why some caller uses it
/** @brief Cancel all pending orders because the round concluded */  // ❌
```

**State what holds now, without history**: comments describe the code as it is. How it got there (dates, "amended",
"previously", "no longer", the PR or review that changed it) belongs in commit messages and PR descriptions, where it
does not go stale.
```cpp
// Correct: the rule as it holds
// - Start refusals: shown on the shared screen; equal, in order.

// Incorrect: the rule with its history
// - Start refusals (2026-12-06, PR #41 review): moved to the shared screen; equal, in order.  // ❌
```

**Inline comments** give a reason the code cannot show, not a description of the next lines:
```cpp
void processInputs() {
  // Drained completely: a message left behind would wait until the next tick
  while (auto msg = sub_->tryTakeMessage()) {
    handleMessage(*msg);
  }
}
```

## Header Organization

**Include Order**: Standard library → Third-party → Local headers
```cpp
#include <memory>      // Standard library
#include <vector>

#include "asio.hpp"    // Third-party

#include <funkyactors/actor.hpp>    // Local headers
#include "snake/game_types.hpp"
```

**Include Guards**: Use either `#pragma once` (preferred for new files) or traditional include guards:
```cpp
// Option 1: pragma once (simpler)
#pragma once

// Option 2: traditional guards (full path in SCREAMING_SNAKE_CASE)
#ifndef SNAKE_GAME_TYPES_HPP
#define SNAKE_GAME_TYPES_HPP
// ...
#endif  // SNAKE_GAME_TYPES_HPP
```

**Namespace Closing**: Add comment for clarity
```cpp
namespace snake {
// ...
}  // namespace snake
```

## Class Organization

**Member Access Order**: `public` → `protected` → `private`
```cpp
class MyClass {
 public:
  // Public interface first

 protected:
  // Protected members for derived classes

 private:
  // Private implementation last
};
```

**Group Related Members** with comments:
```cpp
class GameEngineActor {
 private:
  // Publishers for sending messages
  PublisherPtr<StateMsg> state_pub_;
  PublisherPtr<EventMsg> event_pub_;

  // Subscriptions for pulling messages
  SubscriptionPtr<DirectionMsg> direction_sub_;
  SubscriptionPtr<TickMsg> tick_sub_;

  // Game state
  GameState game_state_;
};
```

## Type Aliases

**Define type aliases** for commonly used pointer types to reduce verbosity:
```cpp
using GameTimerPtr = std::shared_ptr<GameTimer>;
template <typename T>
using TopicPtr = std::shared_ptr<Topic<T>>;
template <typename T>
using PublisherPtr = std::shared_ptr<Publisher<T>>;
template <typename T>
using SubscriptionPtr = std::shared_ptr<Subscription<T>>;
```

## Parameter Passing

**Pass by const reference** for read-only complex types:
```cpp
Point getNextHeadPosition(const Snake& snake);
bool isBiteDropFoodMode(const GameState& state);
```

**Pass by value** for:
- Small POD types (int, bool, enum)
- When taking ownership and modifying (functional style)
```cpp
Point wrapPoint(Point p, const Board& board);
Snake moveSnake(Snake snake, const Board& board, bool is_eating);
```

**Forward references** for template perfect forwarding:
```cpp
template <typename TFn>
void process(TFn&& fn);
```

## const Correctness

**Mark read-only parameters** as `const&`:
```cpp
void processState(const GameState& state);
```

**Mark non-mutating methods** as `const`:
```cpp
bool operator==(const Point& other) const;
size_t length() const;
```

**Mark const member variables** when they never change after construction:
```cpp
class Board {
  const int width_;
  const int height_;
};
```

## auto Usage

**Use auto** for:
- Complex template return types
- Structured bindings
- Iterator types
- Lambda captures

```cpp
// Complex template return types
auto result = makePipe(transform1, transform2, transform3);
auto pipeline = with_effect_handling(process_fn, effect_handler);

// Structured bindings
auto [new_state, score_delta, food_effect] = processTick(state, tick);
auto [snakes, scores, directions] = extractGameData(state);

// Iterators
for (auto it = container.begin(); it != container.end(); ++it) { }
// Or better: range-based for
for (const auto& item : container) { }
```

**Avoid auto** when type clarity is important:
```cpp
// Prefer explicit type for clarity
int score = calculateScore();  // Better than: auto score = calculateScore();
bool is_alive = checkAlive();  // Better than: auto is_alive = checkAlive();
```

## Internal Linkage in .cpp Files

**Use unnamed (anonymous) namespace** for internal helpers in `.cpp` files:
```cpp
// In game_engine_actor.cpp
namespace {

// Internal helper function
bool isBiteDropFoodMode(const GameState& state) {
  return state.collision_mode == CollisionMode::BITE_DROP_FOOD;
}

// Internal helper types
struct CollisionResult {
  PerPlayerSnakes snakes;
  std::vector<Point> dropped_food;
};

}  // namespace

// Public functions from .hpp follow below
void GameEngineActor::processInputs() { ... }
```

This prevents name collisions and keeps internal implementation details from leaking to other translation units.

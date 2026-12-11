---
name: functional-programming
description: "Functional programming conventions of this repo: lens/traversal/view naming (over_, view_), with_ decorators, bindFront parameter order, functional helpers that return successors instead of mutating parameters. Load before writing, changing or reviewing state transformations, lenses, views, pipes or functional helpers."
---

# Functional Programming Conventions

Conventions for the functional core: state transformations, lenses, views, decorators and helpers.

## Lens & Traversal Naming

**Goal:** Consistent, self‑descriptive helpers for accessing and updating parts of complex state.

| Pattern | Meaning | Type | Returns |
|---------|----------|------|---------|
| `over_X` | Apply a transformation to one sub‑part of a structure (modify X) | Lens (setter) | Updated structure |
| `over_X_viewing_Y` | Apply a transformation to X while reading Y as context | Lens (setter) | Updated structure |
| `over_each_X` | Apply a transformation to every element of a contained list | Traversal (setter) | Updated structure |
| `view_X` | Extract sub‑parts from a structure (read-only) | View (getter) | Extracted value(s) |

**Lens vs View Distinction**
- **Lenses (`over_*`)**: Focus on a part of state, apply a transformation, return updated state. These are the *setter* side of lenses.
  - `over_X`: Mutate X only
  - `over_X_and_Y`: Mutate both X and Y
  - `over_X_viewing_Y`: Mutate X while viewing Y as read-only context
  - `over_X_and_Y_viewing_Z`: Mutate X and Y while viewing Z as read-only context
- **Views (`view_*`)**: Standalone functions that extract parts of state for read-only access. These are *getters*.

**Rules**
- Always use lowercase snake_case.
- Name the focused part explicitly (e.g. `over_snakes`, `view_board_and_snakes`).
- Add `_combining_scores` suffix when the helper accumulates score effects.
- Use `over_` prefix for lenses that modify and return updated state.
- Use `_viewing_` infix to indicate read-only context fields in lenses.
- Use `view_` prefix for standalone getter functions.

**Examples**
```cpp
// Lens (modifier): updates steering_authority_state, views snakes as context
GameState new_state = over_steering_authority_state_viewing_snakes(state, try_add_fn);

// Lens (modifier): updates snakes, views board and food as context
GameState new_state = over_snakes_viewing_board_and_food(state, moveSnakes);

// Lens (modifier): updates both food and scores, views snakes as context
GameState new_state = over_food_and_scores_viewing_snakes(state, handleEating);

// Traversal (modifier): calls function multiple times (once per alive snake)
GameState new_state = over_each_alive_snake_combining_scores(state, move_snake);

// View (getter): extracts board and snakes for read-only access
Point pos = view_board_and_snakes(state, generateRandomPosition);
```

**Rationale:**
- `over_` prefix clearly signals state modification
- `_viewing_` infix explicitly marks read-only context, preventing confusion about which fields are mutable
- `view_` prefix for standalone getters aligns with lens terminology and makes extractors easily searchable
- This keeps transformations declarative, composable, and self-documenting

## Function Decorators

**Goal:** Consistent naming for higher-order functions that wrap other functions to add behavior.

**Pattern:** Use `with_` prefix for decorators that wrap functions to add cross-cutting concerns like effect handling, logging, retry logic, etc.

**Rules**
- Use `with_X` when wrapping a function to add X behavior
- Common in functional programming for resource management, effect handling, etc.
- The decorator returns a new function with enhanced behavior

**Examples**
```cpp
// Decorator: wraps a function to automatically handle effects
auto process_with_effect_handling = with_effect_handling(process_fn, effect_handler);
state = process_with_effect_handling(state, event);

// Decorator: wraps a function to add logging
auto compute_with_logging = with_logging(compute_fn, logger);
```

**Rationale:**
The `with_` prefix for decorators is a well-established convention in many languages (React HOCs, Python context managers, etc.). It naturally reads as "do X with Y added" and is kept separate from lens/view naming to avoid confusion.

## Parameter Ordering for bindFront

**Rule:** Functions used with `bindFront` must have bound parameters **first**, before lens-provided parameters.

```cpp
// Correct: bound params first, lens params last
ReturnType func(BoundParam1, BoundParam2, LensParam1, LensParam2);

// Usage with bindFront
state = over_lens_params(bindFront(func, bound_arg1, bound_arg2))(state);
```

**Example:**
```cpp
// addPlayer: bound (player_id, pos, dir, len) then lens (snakes, scores, dirs)
std::tuple<PerPlayerSnakes, PerPlayerScores, PerPlayerDirectionQueue>
addPlayer(PlayerId player_id, Point pos, Direction dir, int len,
          PerPlayerSnakes snakes, PerPlayerScores scores, PerPlayerDirectionQueue dirs);

state = over_snakes_scores_and_pending_directions(
    bindFront(addPlayer, PlayerId{"p1"}, Point{5, 10}, Direction::RIGHT, 7)
)(state);
```

## Functional helpers

**No non-const reference parameters in functional helpers**: a helper that evolves a value takes it by value and
returns the successor, together with any outputs it produced; read-only complex inputs stay `const&`.
```cpp
// Correct: the mutation is visible in the result
std::tuple<ActiveOrders, PerPlayerDirection> takeNextMoves(ActiveOrders active);

// Incorrect: hidden mutation through the parameter
PerPlayerDirection takeNextMoves(ActiveOrders& active);  // ❌
```
Mutating a function-owned local value and loop references inside a function are fine. Actor shells, which persist
state by design, are not covered by this rule.

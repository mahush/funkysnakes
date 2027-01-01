# Conventions of this repo

## Role Declarations

Each owner, Platform Guarantee, Platform Assumption, Domain Application, Domain System Boundary and execution interface
declares its ESA role in the doc comment that states it, inside its namespace, as the last line `@esa role <role>`.
`<role>` is one of `Domain Authority`, `Domain Policy`, `Platform Authority`, `Platform Policy`, `Platform Guarantee`,
`Platform Assumption`, `Domain Application`, `Domain System Boundary` or `Execution interface`.

```cpp
namespace scoring_policy {

/**
 * Orbital Scoring Policy - decides what arena events are worth and when points count
 * ...
 *
 * @esa role Domain Policy
 */
```

- One declaration each, in the main header. A nested Authority declares `Domain Authority` like any other; that it is
  nested follows from its outer Authority holding its state.
- Vocabulary (shared types, events, identities), mechanics and test access declare no role.
- `@esa` is not a Doxygen command. If `-Wdocumentation` is ever enabled, register it with
  `-fcomment-block-commands=esa`; Doxygen would need an `ALIASES` entry.

## Mechanics Headers

Plumbing of a semantic artifact that introduces no domain decision (lens adapters, event-type conversion and
accumulation, counters, clearing transient fields) goes into a private `<module_name>_mechanics.hpp` next to the
module's `.cpp`, in namespace `<module>::mechanics`. The meaningful transition sequence, rules and guards stay in the
module's `.cpp`. Small or pure is not the criterion: a helper containing a meaningful choice stays in the `.cpp`. When
the state's fields are private, lenses over them are written inside the friended transition that composes them; the
mechanics header then holds only plumbing that needs no access to the state.

```
semantic_artifacts/src/domain/orbital/arena_authority.cpp            // step sequence, activation, completion rules
semantic_artifacts/src/domain/orbital/arena_authority_mechanics.hpp  // event conversion and accumulation
```

Domain-free container operations (selecting a variant's alternatives, filtering, folding, indexing, looking up, taking
and comparing map entries) belong to no artifact's mechanics header: take them from `include/snake/container_utils.hpp`
(namespace `snake::containers`), whose tests pin each stated guarantee, and add a missing one there with its test. The
keys, predicates, reducers and order an artifact passes to them are its choices and stay in its `.cpp`. Do not hide a
choice behind a bookkeeping name: a `recordX` that also closes a window states a rule, so state it where it is decided.
A bespoke helper earns its name when it states one rule and is named after that rule, also with a single caller
(`roundIsOver`); a helper that only moves steps out of the place that decides them does not.

Calls read `containers::` and `mechanics::`, so each call site shows on which side of the delegation boundary it lands.
The `.cpp` holds the meaning and is reviewed as such; its mechanics header is reviewed as that artifact's plumbing; a
container operation is checked only against its guarantee and tests, and may change freely within them. Changing a
guarantee or its test changes what every user relies on.

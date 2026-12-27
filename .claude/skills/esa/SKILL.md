---
name: esa
description: "Executable Semantic Architecture (ESA) in this repo (semantic_artifacts/, realizations/): loads the ESA Rule Set for Agents from Basic Memory (its basics plus the rule groups the work needs), plus where mechanics go. Load at the start of any session that designs, plans, reviews or classifies ESA or Orbital changes, before the first proposal or question."
---

# Executable Semantic Architecture

## Load the ESA Rule Set first

Read the Basic Memory note **ESA Rule Set for Agents** with `bm_read` (project `mattimemory2026/personal`,
`coding/funkyposts/blog/executable-semantic-architecture/esa-rule-set-for-agents`), one `section` per call, following
the continuation line when a read is cut. Do it before the first proposal or question, not when asked to: having it
listed is not the same as having read it.

1. **Always** read the basics: `How to use this note`, `Core idea`, `Glossary`, `Decision path for a piece of code`,
   `Working practice` and `Not settled: ask, do not invent`.
2. **Then** read every rule group the work touches; when unsure whether a group applies, read it:
   - `A. Meaning and mechanics`
   - `B. Domain Authorities`
   - `C. Domain Policies`
   - `D. Scope, boundary and execution interface`
   - `E. Domain Application and composition`
   - `F. Time, order and topology`
   - `G. Platform decisions and realizations`
   - `H. Testing and conformance`
   - `I. Changing, reviewing and delegating`
3. When a rule you read cites a rule of a group you have not read, read that group too.

To review or classify a PR, follow the same steps. Group I always applies, as it decides what an AI may settle;
choose the other groups by the files and roles the diff touches, and read a further group when a finding needs it
rather than up front.

The "Working practice" section holds rules on applying ESA effectively; new ones go there (W<n>, with the case they
come from).

## Terms

These add to the Rule Set's glossary:

- **Fact:** what is true at one moment, or what has just changed, as its owner established it.
- **Intent:** what an owner decided should happen outside its own state, returned for others to carry out.
- **Admitted input:** the calls a contract covers. Beyond them the callee promises nothing.
- **Nested Authority:** an Authority whose state another Authority holds and drives.
- **Projection:** a view put together from what owners answer. It decides nothing.
- **Delegation boundary:** the line below which code is checked only against its guarantees and tests, not reviewed for
  meaning.
- **Pinned behavior:** behavior that looks unintended but is kept on purpose, with a test, until someone decides the
  rule.

## Orient in the Code

Before planning a change or reviewing one, choose what to read around it with the ESA model (queries in CLAUDE.md, "ESA
model"): `context` and `deps --reverse` for the owners, realizations and front ends it may affect, `tests` for the
behavior already pinned, `calltree` for the level of a large owner the change belongs to.

## Role Declarations

Each owner, Platform Guarantee, Platform Assumption, Domain Application, Domain System Boundary and execution interface declares its ESA role in the doc
comment that states it, inside its namespace, as the last line `@esa role <role>`. `<role>` is a term of the rule set's glossary: `Domain Authority`, `Domain Policy`,
`Platform Authority`, `Platform Policy`, `Platform Guarantee`, `Platform Assumption`, `Domain Application`, `Domain System Boundary` or `Execution interface`.

```cpp
namespace scoring_policy {

/**
 * Orbital Scoring Policy - decides what arena events are worth and when points count
 * ...
 *
 * @esa role Domain Policy
 */
```

- One declaration each, in the main header. A nested Authority declares `Domain Authority` like any other;
  that it is nested follows from its outer Authority holding its state.
- Vocabulary (shared types, events, identities), mechanics and test access declare no role.
- `@esa` is not a Doxygen command. If `-Wdocumentation` is ever enabled, register it with
  `-fcomment-block-commands=esa`; Doxygen would need an `ALIASES` entry.

## Mechanics Headers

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

Domain-free container operations (selecting a variant's alternatives, filtering, folding, indexing, looking up,
taking and comparing map entries) belong to no artifact's mechanics header: take them from `include/snake/container_utils.hpp`
(namespace `snake::containers`), whose tests pin each stated guarantee, and add a missing one there with its test.
The keys, predicates, reducers and order an artifact passes to them are its choices and stay in its `.cpp`.
Do not hide a choice behind a bookkeeping name: a `recordX` that also closes a window states a rule, so state it
where it is decided. A bespoke helper earns its name when it states one rule and is named after that rule, also with
a single caller (`roundIsOver`); a helper that only moves steps out of the place that decides them does not.

Calls read `containers::` and `mechanics::`, so each call site shows on which side of the delegation boundary it
lands. The `.cpp` holds the meaning and is reviewed as such; its mechanics header is reviewed as that artifact's
plumbing; a container operation is checked only against its guarantee and tests, and may change freely within them.
Changing a guarantee or its test changes what every user relies on.

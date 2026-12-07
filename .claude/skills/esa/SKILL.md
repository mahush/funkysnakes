---
name: esa
description: "Executable Semantic Architecture (ESA) in this repo (semantic_artifacts/, realizations/): loads the ESA Rule Set for Agents from Basic Memory in full, plus where mechanics go. Load at the start of any session that designs, plans, reviews or classifies ESA or Orbital changes, before the first proposal or question."
---

# Executable Semantic Architecture

## Load the ESA Rule Set first

Read the Basic Memory note **ESA Rule Set for Agents** in full with `bm_read` (project `mattimemory2026/personal`,
`coding/funkyposts/blog/executable-semantic-architecture/esa-rule-set-for-agents`), following the continuation line when
a read is cut. Do it before the first proposal or question, not when asked to: having it listed is not the same as
having read it. Its "Working practice" section holds rules on applying ESA effectively; new ones go there (W<n>, with
the case they come from).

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

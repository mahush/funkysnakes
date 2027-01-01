---
name: esa
description: "Executable Semantic Architecture (ESA): put the product's meaning into owners and keep all other code mechanical. Load before planning, writing, changing or reviewing any code, before the first proposal or question."
---

# Executable Semantic Architecture

ESA concentrates the product's **meaning** in **semantic artifacts**, above all its **owners**, so that all other code
is **mechanics**: it carries meaning out and adds none. Shape the code that way. Then each piece of meaning can be read
in one place, and a realization can change while the domain stays as it is. (CORE-01, REAL-01)

## Working with ESA

What to mind when you plan, write or review code; report only what it turns up. (working practice, no ESA rule)

**Before you start**

- Know whether the task preserves meaning (rule 1) or changes it, which owners it may touch, and what evidence will show
  that. (CHG-03, CHG-46)
- Find the semantic artifacts involved with the project's own queries for them, if its `CLAUDE.md` names any. Read their
  contracts first and reason from them, not from the shape of the code: a path that handles a case is no evidence that
  the case occurs.
- Read each [reference](#references) the task reaches.

**While you work**

- This is about the product's meaning. Build and developer tools have none; generators and conformance harnesses count,
  because they decide what the product does or what passes as correct. (CHG-08)
- Look for **leaked meaning** in the code you write and the code you work on. It looks like plumbing: a default, filter,
  guard or early return, an order, what happens at the start or end of something, what the code relies on a link or
  component to do. Ask of each whether it is meaning or mechanics. If all of it is mechanics, say what shows it; the
  rest of this section doesn't apply. (CORE-10, CHG-10)
- Put meaning in its home: a decision or a rule of state in exactly one owner, a guarantee or an assumption stated once,
  an interaction at the boundary. Start from the owners that exist: what must agree with the rules of one belongs to it.
- Ask the developer when meaning has no home, when its answer is open, or when you would change existing meaning that
  the task did not ask for, platform meaning included. Show from the contracts, or by a check, that the case can occur,
  and propose an answer with its alternatives. Leave that part open, visibly, and go on with what doesn't depend on it.
- Change the domain first and its realizations after it. (CHG-21)

**Before you finish**

- Every such choice in the code you changed or reviewed is either meaning with a home or mechanics, and you can say what
  shows it.
- Each rule the task touched can be read in one owner, in one piece. The Domain Application runs the domain ones without
  a realization, and all wiring passes the wiring test (rule 12).
- Tests or histories show the intended change or that nothing meaningful changed. Every expectation that changed belongs
  to an intended change, and you state the limits of the evidence.
- The closing check of each reference you used holds.
- Only if you struggled, because a rule was missing, unclear, wrong or in conflict with another, or you had to work
  around this skill, write one line of visible text per struggle:
  `REFLECT esa | struggle: <what happened, at which rule or line> | settled by: <what resolved it, or open> | idea: <one change to the skill, a working practice or a full rule by its ID>`

## Rules

**Meaning**

1. **Meaning** is everything whose change could change what the product does or what others may rely on. Its kinds are
   product decisions, an Authority's rules for how state evolves, Platform Guarantees and Platform Assumptions, and the
   interactions at the boundary. (CORE-14, CORE-31, CORE-33, CHG-01, CHG-48)
2. **Product decision:** a choice where a reasonable alternative would change the product's behavior. Constants,
   mappings, orderings, filters and defaults count alike. (CORE-06)
3. **Mechanics:** code whose behavior the owners and stated guarantees already fix, so every option behaves the same.
   Purity, size and location don't make code mechanical; a claim that it is needs evidence. (CORE-07, CORE-09, CHG-10)
4. **Domain or platform:** **domain** semantics say what the product means, however it is realized; they would still
   make sense with the whole product in one process. **Platform** semantics exist only because of how the product is
   realized, such as retries or deduplication. Both are meaning, both shape what users experience, and their owners are
   found by the same tests. (CORE-16, CORE-18, CORE-28)

**Owners**

5. **Authority:** owns how a meaningful state may evolve. Rules that must agree with each other share one Authority;
   states whose rules need not agree get separate ones. (OWN-01, OWN-05)
6. **Policy:** owns a stateless choice that need not agree with the rules of the state it is applied to. It is a
   constant, or takes facts and returns answers. A function from a state to its successor is Authority work, however
   pure. (OWN-35, OWN-39, OWN-41)
7. **Applying is not owning:** an Authority that applies a Policy's answer does not own that decision. (CORE-22, OWN-47)
8. **Fact:** what an Authority established in its own state. A Policy establishes none: it answers what a fact means.
   Others receive a fact, perhaps late, or ask the Authority through its queries; they never read its representation.
   (CORE-23, CORE-26, OWN-21, OWN-49)
9. **Every input has a result:** an owner defines one for each input that can arrive in the intended realizations,
   stale, duplicate and out of scope included. (OWN-28)
10. **Every input is explicit:** an owner is given all it needs as parameters, such as other owners' facts, time and
    randomness, and fetches nothing itself. The same inputs give the same result. (OWN-27)

**Composition**

11. **Boundary:** the interface through which counterparts, the users and other systems outside, meet the product. It
    declares interactions and decides nothing. (APP-06, APP-07)
12. **Wiring** connects owners. The **wiring test** asks of each condition: does it pass on an owner's answer, or decide
    what follows from a fact? The second is a decision that leaked. (APP-34, APP-38)
13. **Domain Application:** the domain owners, and only they, wired together in one process. It is the only executable
    model of the domain and the reference for every realization. Behavior is stated once, by its owner; tests give
    evidence for it, and prose gives the reasons. (CORE-33, CORE-36, APP-25, APP-26)
14. **Platform Application:** domain and platform owners wired together for one topology, possibly as one composition
    per device. It is optional, belongs to one realization and is never the reference. (REAL-39, REAL-41)

**Realization and change**

15. **Realization:** one way to build and deploy the product. It adds only platform semantics, made explicit and owned
    where they decide, and mechanics. Within its declared guarantees and assumptions it shows at the boundary what the
    Domain Application shows. If it would answer an ordinary action of a user differently, that is a domain rule, not a
    platform one: give it a domain owner, or put the action into a declared stage outside the scope. (REAL-01, REAL-52)
16. **Guarantee or assumption:** a property of the platform that others rely on. Neither decides anything or has an
    owner. A broken **Platform Guarantee** is a defect of the platform, so no owner defines a result for it. A broken
    **Platform Assumption** can happen, so its outcome is defined, and that is a decision with an owner. (REAL-51 to
    REAL-53)
17. **Meaning is the developer's:** rules, guarantees, assumptions, the boundary, permitted variation and expected
    outcomes, for domain and platform alike. Yours are mechanics, algorithms, representations and which histories to
    explore. Never adjust an expectation to fit an implementation: change the implementation, or take the difference to
    the developer. (CHG-48 to CHG-51)

## References

- **A term you are not sure of:** [terms.md](terms.md)
- **Add, split or change an Authority or Policy, or its contract:** [owners.md](owners.md)
- **Scope, boundary, front ends, time and randomness, wiring, admission, lifecycle phases:**
  [domain-application.md](domain-application.md)
- **Platform semantics, and whatever else only a realization has:** links, lateness, lost or repeated messages, owners
  on several devices, a library that decides something: [realization.md](realization.md)
- **Histories, conformance runs, comparing a realization, a failing comparison:** [conformance.md](conformance.md)
- **Classify, review, split or delegate a change:** [change.md](change.md)
- **Write an artifact's code in this repo:** [conventions.md](conventions.md), how a doc comment declares the ESA role
  and where mechanics go
- **Anything these files don't settle**, such as recovering decisions from old code: the full rule (below)

## Source

The rules condense the ESA Rules in Basic Memory (project `personal`, `Coding/Semantic Architecture/ESA Rules/`), and the
full rules win. Cite rules by their IDs. To read one, search its note:

```text
bm_search(project="personal", identifier="ESA Rules — REAL Realization", query="\"REAL-52 —\"", lines=5)
```

The notes are CORE Shared Basis, OWN Owners, APP Domain Application, REAL Realization, CONF Conformance, CHG Change and
Delegation, ADOPT and META, and Terms.

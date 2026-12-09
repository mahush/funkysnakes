---
name: esa-explore
description: Answer what a product does, and find where that is decided, through the owners of an ESA (Executable Semantic Architecture) codebase instead of broad search. Use first for any behavioral question - how, when or why something happens in the game, what a rule is, which component decides it, where a behavior would change - in a repo with semantic artifacts (Domain Authorities, Policies, a Domain Application), such as funkysnakes' Orbital Orders and classic snake. Read-only; not for designing, reviewing or classifying changes.
---

# ESA Explore

In an ESA codebase every meaningful decision has one executable home, its **owner**. Answer a behavioral question by
finding the owners and reading their contracts, not by reconstructing the behavior from the code that carries it out.
Structural queries, where the navigation offers them, grep and LSP support this: use them to locate a symbol a contract
names, an owner's dependencies or the users of a query, after reading the owner statements, not instead of them.

## Terms

The ESA terms used here (owner, Domain Authority and Policy, public contract, semantic artifact, establishing a fact)
are defined in the Basic Memory note **FunkyPosts Blog Glossary** (project `mattimemory2026/personal`,
`Coding/funkyposts/Blog/FunkyPosts Blog Glossary.md`). Read it with `bm_read` before step 1 unless it is already in
context.

## Procedure

1. **Navigation.** Read the repository's navigation: [navigation.md](navigation.md) for funkysnakes; in another
   repository, the ESA section of its CLAUDE.md or README.
2. **Concern and scope.** Restate the question in domain terms and name the scope it belongs to. Decide domain or
   platform: would the question still make sense with the whole product in one process? If not, it is a platform
   question.
3. **Owner statements.** Run the navigation's command that prints one statement per owner. Pick the candidate owners
   from these statements, not from grep hits for the question's words. A name in the question that matches no owner
   may be stale or colloquial: map it to the owners whose statements cover the concern, and say so. For a name that
   looks like an owner's, `git log --oneline -S '<name>'` shows whether it was renamed or removed.
4. **Contracts.** For each candidate, read the header's doc comment and its public contract: construction,
   transitions and queries, or the Policy's answers. Follow its "out of scope" and "does not own" references to the
   neighbouring owners; that is how a concern spanning several owners is assembled. Read the implementation only
   where the header leaves the answer open, and the owner's focused tests where you need cases.
5. **Composition and boundary, as relevant.** Where the answer depends on order or timing across owners, read the
   Domain Application's declared sequence; a composition-site query, where the navigation offers one, shows where the
   sequence uses an owner. For what a counterpart can do or see, read the boundary; for time and
   randomness, the execution interface.
6. **Platform, only as needed.** For questions of realization, read the platform owners and the realization's
   declared contracts. The domain owners stay primary.
7. **Stop** when every part of the answer rests on an owner's statement or contract.

## Do not

- **Infer intent from mechanics.** Realization code, front ends, adapters and tests carry out decisions. Behavior
  visible only there is a possible leak with an unknown owner: report it as such.
- **Invent.** A rule no owner states is an unresolved decision: name it and the alternatives that would change the
  behavior. Do not supply an expected behavior or a missing owner.
- **Take a code path for a reachable case.** Cite the contract statements that make a case reachable.
- **Change files.** Exploration is read-only.

## Owner report

1. **Answer:** in domain terms, a few sentences.
2. **Owners:** a table of owner (kind, domain or platform), what it decides for this question, and `file:line`.
3. **Connections:** the facts passed between the owners and, where it matters, the declared sequence.
4. **Open:** unresolved decisions, stale names mapped to owners, suspected leaks, anything not verified.

Quote the owners' rule statements briefly where they settle a point.

## Failure handling

- **No owner fits:** the question may lie outside the modeled scopes, such as presentation only. Say so, then search,
  and label the result as outside the owners.
- **Two owners state the same rule:** report both locations; do not pick one.
- **Comment and code disagree:** report both; what runs is the code with its tests. Do not decide which is intended.
- **The question turns into design, review, classification or a change:** stop exploring and load the full ESA rule
  set (in funkysnakes: the `esa` skill).

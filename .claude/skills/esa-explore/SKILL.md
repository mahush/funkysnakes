---
name: esa-explore
description: Answer what a product does, and find where that is decided, through the owners of an ESA (Executable Semantic Architecture) codebase instead of broad search. Use first for any behavioral question, also one that comes up while planning, changing or reviewing code - how, when or why something happens in the game, what a rule is, which component decides it, where a behavior would change - in a repo with semantic artifacts (Domain Authorities, Policies, a Domain Application), such as funkysnakes' Orbital Orders and classic snake. Read-only: it answers the question; the design, review or classification itself follows other skills.
---

# ESA Explore

In an ESA codebase every meaningful decision has one executable home, its **owner**. Answer a behavioral question by
finding the owners and reading their contracts, not by reconstructing the behavior from the code that carries it out.
The navigation's structural queries derive how the owners are related from the code; grep and LSP locate what a
contract names. Use both after reading the owner statements, not instead of them.

## Terms

- **Authority:** owns how a meaningful state may evolve. Only it defines what a valid change is.
- **Policy:** owns a meaningful stateless choice: a constant, or a mapping from facts to answers.
- **Owner:** an Authority or a Policy. Domain ones own what would still make sense with the whole product in one
  process, platform ones what exists only because of how the product is realized.
- **Public contract:** the operations at which an owner meets its users: an Authority's construction, transitions and
  queries, a Policy's answers.
- **Semantic artifact:** every owner, and the Domain System Boundary, which decides nothing itself.

## Procedure

1. **Navigation.** Read the repository's navigation: [navigation.md](navigation.md) for funkysnakes; in another
   repository, the ESA section of its CLAUDE.md or README. It names the statement listing and, where the repository
   has them, the structural queries this procedure uses.
2. **Concern and scope.** Restate the question in the domain terms of the repository's glossary, if it has one (in
   funkysnakes: the `glossary` skill), and name the scope it belongs to. Decide domain or platform: would the question
   still make sense with the whole product in one process? If not, it is a platform question.
3. **Candidates.** Run the statement listing. Pick the candidate owners from these statements, not from grep hits for
   the question's words. A name in the question that matches no owner may be stale or colloquial: map it to the owners
   whose statements cover the concern, and say so. For a name that looks like an owner's, `git log --oneline -S
   '<name>'` shows whether it was renamed or removed.
4. **Relations.** For each candidate, run the context query: it shows how the owner relates to others (e.g.
   applies, composes, nests, references), where the Domain Application uses it, and, for an owner reached only
   through another, which owner to look at next. Follow these relations to assemble a concern that spans several
   owners. The headers' "out of scope" and "does not own" statements say why a boundary lies where it does; without
   structural queries, follow them alone.
5. **Contracts.** Read the doc comment and public contract of each owner the answer rests on: construction,
   transitions and queries, or the Policy's answers. Where the header leaves the answer open, descend level by level:
   run the call tree query on the owner or one of its functions, pick the function that decides from the signatures,
   and read that function's body; repeat from there if it delegates. For cases, run the test names query and read the
   tests whose names bear on the question. Without these queries, read the owner's source and its test file.
6. **Composition.** Peer owners exchange facts only through what composes them: the Domain Application, or the
   Authority they are nested in. So for a concern spanning several owners, read where that composer connects them: the
   declared sequence, and the composition sites the context query names. They settle order, timing and which facts
   each owner receives. For what a counterpart can do or see, read the
   boundary; for time and randomness, the execution interface.
7. **Platform, only as needed.** For questions of realization, read the platform owners and the realization's
   declared contracts. The domain owners stay primary.
8. **Affected neighbours, when the question asks where a behavior would change or where a change would reach.** Name
   the owners that depend on the deciding owner (the reverse dependency query). Then search the whole repository for
   uses of its types and constants: outside the semantic artifacts, the query names only the files that call its
   functions. Weighing what a change would do to them is change work, not exploration (see Failure handling).
9. **Stop** when every part of the answer rests on an owner's statement or contract.
10. **Reflect.** After the owner report, write one line in your visible text, from what happened in this run:
    `REFLECT esa-explore | settled by: <the step or query that gave the answer, or none> | wasted: <steps or reads that added nothing, or none> | worked around: <where you left the procedure, and why, or none> | would have helped: <one concrete change to the skill, navigation or model, or none>`

## Do not

- **Infer intent from mechanics.** Realization code, front ends, adapters and tests carry out decisions. Behavior
  visible only there is a possible leak with an unknown owner: report it as such.
- **Invent.** A rule no owner states is an unresolved decision: name it and the alternatives that would change the
  behavior. Do not supply an expected behavior or a missing owner.
- **Take a code path for a reachable case.** Cite the contract statements that make a case reachable.
- **Take a missing relation for absence.** The structural queries see static references only.
- **Change files.** Exploration is read-only.

## Owner report

1. **Answer:** in domain terms, a few sentences.
2. **Owners:** a table of owner (kind, domain or platform), what it decides for this question, and `file:line`.
3. **Connections:** how the owners relate (e.g. applies, composes, nests, references), the facts passed between
   them and, where it matters, the declared sequence with its composition sites.
4. **Affected neighbours:** only when step 8 applies.
5. **Open:** unresolved decisions, stale names mapped to owners, suspected leaks, anything not verified. Suspected
   leaks include a plain reference between two Authorities, which may couple peers, and code on the path that belongs
   to no semantic artifact.

Quote the owners' rule statements briefly where they settle a point.

## Failure handling

- **No owner fits:** the question may lie outside the modeled scopes, such as presentation only. Say so, then search,
  and label the result as outside the owners.
- **Two owners state the same rule:** report both locations; do not pick one.
- **Glossary and owner disagree:** report both. A definition says what a word means; the rule is the owner's.
- **Comment and code disagree:** report both; what runs is the code with its tests. Do not decide which is intended.
- **No structural queries:** the repository has none, or their setup is missing. Use the statement listing and the
  headers' "out of scope" statements, and say that the relations were not derived from the code.
- **The listing reports what it could not place:** a namespace without a role, or a declaration no translation unit
  reaches. Name it under Open; the relations around it are incomplete.
- **The question turns into design, review, classification or a change:** stop exploring and load the ESA rules
  (in funkysnakes: the `esa` skill).

---
name: glossary-bootstrap
description: Derive a project glossary (GLOSSARY.md) from an existing codebase, unattended.
disable-model-invocation: true
---

<!--
Builds on ideas from https://github.com/doublej/claude-skills/tree/main/code-glossary (harvesting terms from code)
-->

# Glossary Bootstrap

Record the **ubiquitous language** a codebase already speaks. The output is `GLOSSARY.md` at the repository root; code
and comments stay as they are. The `glossary` skill holds the rules: first load it for what earns an entry, and read its
`entries.md` for how to define one and the format. An existing `GLOSSARY.md` gets the terms it lacks and keeps its
entries.

Cover the whole codebase unless the caller names an area. Run unattended: where the code is inconsistent, use the word
you recommend and report the inconsistency.

## Steps

1. **Orient.** Read the README, the agent instructions and the architecture documents.
   *Done when* you have listed the directories of the project's own sources, the bounded contexts they belong to, and
   every place that already defines vocabulary. A term defined there has its source.
2. **Harvest.** From the repository root, run `python3 <this folder>/inventory.py`. It lists the types, enum values,
   constants, namespaces and frequent words that no entry has in its name: a search aid, most of which earns no entry.
   Add what it cannot see: terms of several words, user-facing text, test names, and commits that rename something.
   *Done when* every directory was searched and each term you keep passes both tests of the `glossary` skill.
3. **Find what each term denotes** in the code and its tests; its name is only a claim. What makes two of them equal,
   who creates them and what ends them tells one concept from another. This is evidence for you: the definition states
   the concept and leaves the rules to their owners.
   *Done when* every definition rests on code you read and passes the test in `entries.md`.
4. **Find clashes.** Search for parts of identifiers as well as words: a whole-word search for `loan` misses
   `LoanExtended`. `inventory.py --uses` lists the terms whose word occurs in several directories.
   - *Synonyms,* several words for one concept: recommend the word the contracts use. A deliberate rename in the history
     outweighs leftovers of the old word.
   - *Overloaded words,* one word for several concepts: recommend a distinct name for each.

   *Done when* you read the uses of each term `--uses` lists and compared each term with its neighbors for a rival.
5. **Write** the glossary.
   *Done when* `check_glossary.py` of the `glossary` skill finds no problem and you have read its hints.
6. **Report** the terms per level and what was not covered. For the developer to decide, list each inconsistency with
   its evidence, file and recommendation: clashing names, and comments that contradict the code.

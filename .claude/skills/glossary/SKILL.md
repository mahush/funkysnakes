---
name: glossary
description: "The project's own vocabulary in GLOSSARY.md: what earns an entry. Load when the meaning of a project word is unclear, before naming a new concept, and before adding or changing an entry."
---

# Glossary

`GLOSSARY.md` at the repository root is the single source for what this project's own words mean. Use them in that
sense in code, comments, commits and answers. What the product does, when and under which conditions is decided by the
semantic artifacts; `esa-explore` finds the one that decides.

**Before writing or reviewing an entry,** read [entries.md](entries.md): how to define it, the format, and how to add it.

## What earns an entry

A term that passes both tests:

1. **Needed.** Leave the entry out: would a reader who knows the other entries misread the word where it is used? *Take
   over* needs none; beside *handover* the context makes it clear.
2. **The project's own.** General vocabulary has its source elsewhere, and a second definition would drift from it:

   | Vocabulary | Source |
   |---|---|
   | Executable Semantic Architecture | `esa` skill: the ESA Rule Set's glossary and the skill's own *Terms* |
   | Owners by name (*Round Authority*) | their `@esa role` declarations, listed through `esa-explore` |
   | Lenses, views, decorators | `functional-programming` skill |
   | Actors, topics | `actor-patterns` skill |

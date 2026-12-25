---
name: glossary-bootstrap
description: Derive a project glossary (GLOSSARY.md) from an existing codebase, unattended.
disable-model-invocation: true
---

<!--
Builds on ideas from:
- https://github.com/mattpocock/skills/tree/main/skills/engineering/domain-modeling (glossary layout)
- https://github.com/doublej/claude-skills/tree/main/code-glossary (harvesting terms from code)
-->

# Glossary Bootstrap

Record the **ubiquitous language** a codebase already speaks, at the domain and the technical level. Run unattended:
record what the code shows, and turn every decision that is the developer's into an open question with a recommendation.

The output is `GLOSSARY.md` at the repository root and one line in the agent instructions (`CLAUDE.md` or `AGENTS.md`)
pointing to it and to this folder's `glossary.py`, which looks up and adds terms; code and comments stay as they are.
Cover the whole codebase unless the caller names an area. If a `GLOSSARY.md` exists, add the terms it lacks, keep its
entries and layout as they are, and record where the code contradicts one as an open question.

## Steps

1. **Orient.** Read the README, the agent instructions and the architecture documents.
   *Done when* you have listed every directory of the project's own sources, tests and tools included, the bounded
   contexts they belong to, and every place that already defines vocabulary.
2. **Harvest.** In the repository's root, run the inventory from this skill's folder:
   `python3 <folder>/inventory.py --ledger <temporary file>`. It lists the types, enum values, constants, namespaces and
   frequent words of every directory that no entry covers yet. Add what it cannot see: the vocabulary of documents,
   user-facing text and test names, terms of several words, and the commits that rename something (in a shallow clone,
   fetch the full history first).
   Decide on every candidate by [What earns an entry](#what-earns-an-entry). One that is left out gets a line in the
   ledger with its reason: *language or library*, *generic term*, *everyday word*, *part of <entry>*, *listed by
   <query>* or *local detail*. A pattern such as `*Tag` may stand for names of one kind, and `<directory>:<name>` limits a
   reason to one directory.
   *Done when* every candidate is kept or has a reason that is true of it.
3. **Derive each meaning from behavior.** A name is a claim to test against what the code and its tests do:
   - *identity*: what makes two of them equal, who issues them
   - *lifetime*: what starts and ends it, what it survives
   - *cardinality*: what it is one-to-one with
   - *ownership*: who may change it, what is irrevocable
   - *order*: what it comes before and after

   Then give the term its [level](#levels).
   *Done when* every kept term has a level and a definition that rests on code you read, and you looked for a test that
   contradicts it.
4. **Find clashes in both directions.** Search for parts of identifiers as well as words: a whole-word search for
   `loan` misses `LoanExtended`. With the kept terms written down as entries, `inventory.py --uses` lists those
   whose word occurs in several directories: read uses of each of them in every bounded context where it occurs.
   - *Synonyms*, several words for one concept within a bounded context: the word the contracts use is canonical. A
     deliberate rename in the history outweighs leftovers of the old word.
   - *Overloaded words*, one word for several concepts anywhere in the codebase, also across bounded contexts: list
     every meaning, each with the distinct name the code already has for it. Where it has none, recommend the word
     together with what it belongs to (*record copy*). That is an open question only if a name in the code would change.

   *Done when* each term `--uses` lists was read for a second meaning, each term was compared with the others of its
   bounded context for a rival, and each clash is settled by this evidence or is an open question. An open one gets its
   entry too, under the recommended name and marked `_Open_`; between equal synonyms that name is the most used one.
5. **Write** the glossary in the [format](#format) below, and the line that points to it.
   *Done when* the inventory finds nothing unaccounted for, `python3 <folder>/check_glossary.py` finds no problem and
   you have read its hints. It checks identifiers, bold words, levels, `_Avoid_` lines and open questions, not the
   meaning.
6. **Report** the number of terms per level and of candidates left out per reason, the open questions with the most
   impact, and what was not covered.

## What earns an entry

A concept this project has a word for, noun or verb, that someone reading the code or choosing a name in it has to know.
Every term that earns an entry gets one, however long the glossary becomes; when in doubt, keep the term.

| Keep | Leave out |
|---|---|
| A core word of the product, also if its everyday meaning fits | A generic programming term in its usual meaning |
| A word with a narrower or different meaning here | A helper, wrapper or alias of a concept that has an entry |
| A distinction the code relies on (*reserved* / *lent* / *returned*) | A local detail that no other part of the code refers to |
| A role or pattern of the architecture, and every component that has it | Components that the code declares and a query lists with their meaning: the introduction names that query |
| A clash: two words for one concept, or one word for two | |
| A term another text of the project explains: one sentence, and where to read on | |

## Levels

- **Domain:** what the product means. The term would still be needed if the whole product ran in one process on other
  technology, and someone who knows only the product can follow the definition.
- **Technical:** how this project realizes, structures or tests the product. A definition may build on domain terms.

The concept decides the level, wherever its code lives. A word with a meaning at each level is an overloaded word. If
the domain test is inconclusive, choose Technical and add an open question.

## Format

```md
# <Project> Glossary

<What it covers; where other vocabulary is defined; that definitions without `_Confirmed_` are inferred; that the two
levels and the `_Code_`, `_Open_` and `_Confirmed_` lines are deliberate additions to the layout of the
`domain-modeling` skill, to be kept when editing.>

## Domain

### <Bounded context or cluster>

**Loan**:
A book in a reader's hands until its **due date**. Extending it does not make it a new loan.
_Avoid_: rental; reservation, which only claims a book
_Code_: `Loan`, `LoanExtended`
_Open_: Loan or rental?

## Technical

### <Bounded context or cluster>

## Overloaded words

| Word | Meanings | Say |
|---|---|---|
| copy | One physical book of a title; a duplicate of a record | *copy*; *record copy* |

## Open questions

- **Loan or rental?** <Evidence, with file.> Recommendation: <answer>.
```

- **Name:** one per entry. Two that only make sense together share one: `**Predecessor** / **Successor**:`.
- **Definition:** one or two sentences: what it is and where its nearest neighbor begins, in words that stay true when
  tuning values, algorithms and file layout change. Other entries it uses are bold at first mention; core words in their
  everyday meaning stay plain.
- **`_Avoid_`:** separated by commas or semicolons, words this project used, now or earlier, or is likely to use by
  mistake. For a word that is right for another concept, name that concept, starting with *which*:
  `reservation, which only claims a book`.
- **`_Code_`:** one to three identifiers to search for: types, functions, fields, enum values or namespaces; without the
  line, the code has none for this concept.
- **`_Open_`:** the title of the open question that can change the entry's name or meaning, so that a reader of the
  entry alone knows it is not settled.
- **`_Confirmed_`:** the source of the developer's approval: this session or a text they approved. Agreement of code,
  comments and tests is evidence only.

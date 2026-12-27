# Glossary entries

## Definition

Say what the word denotes, in one sentence if possible. The test: **the definition stays true when a rule of the game
changes.** What fails it is semantics and belongs to its owner.

| With semantics | Definition |
|---|---|
| A player's choice of a **target**, which becomes their **selection** at once. Correcting it is a new submission. | The act by which a player issues an **order**. |

## Format

```md
**Loan**:
A book in a reader's hands.
_Avoid_: reservation, which only claims a book
```

- **Name:** an easy word that non-native speakers know, such as *outlook* rather than *prospect*. One per entry; two
  that only make sense together share one: `**Predecessor** / **Successor**:`.
- **Definition:** other entries it uses are bold at first mention.
- **`_Avoid_`** (rare): another entry that is easily confused with this one, and after *which*, what it is right for.
  Several are separated by semicolons.
- **Level:** *Domain* if the term would still be needed with the whole product in one process on other technology,
  otherwise *Technical*. A domain definition uses domain terms only.
- **Order:** alphabetical within each level.

## Write

Once the developer approved an entry, add it with `python3 .claude/skills/glossary/glossary.py add` (see `add --help`),
which keeps the format. After editing the file by hand, run `python3 .claude/skills/glossary/check_glossary.py`; after
changing a script, `python3 -m unittest discover .claude/skills/glossary`.

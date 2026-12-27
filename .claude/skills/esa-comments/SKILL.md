---
name: esa-comments
description: "Comments in ESA code (semantic_artifacts/, realizations/): default none, content goes to its home. Load before writing, changing or reviewing code there, doc comments included."
---

# ESA Comments

**Default: no comment.** Code is the single source of truth for behavior, and everything else has a **home** outside
the code. This covers doc comments on public contracts too.

Take each statement of a comment on its own and send it to the first home that matches:

| Statement | Home |
|---|---|
| Already said by code or test names, here or in another artifact | None: delete it |
| A product rule, platform guarantee or assumption that no code states | A semantic artifact: propose it to the developer |
| Anything else code can express | A name, type, extracted operation, assertion or test name |
| Why the product behaves this way; that a value is provisional, and why it was chosen | Product documentation |
| Why it is structured or realized this way | Decision record |
| What a term means | Glossary |
| Something to do: a question to decide, a defect to fix | Issue tracker, as a task |
| How to work in this codebase | `CLAUDE.md` or a skill |
| Why this change was made | PR description |

"Homes of Knowledge" in `CLAUDE.md` says where these are.

## Exceptions

A comment stays, as short as possible, when it is:

- in the header that declares an `@esa role`: what the artifact decides or promises, and what it does not. The header's
  other statements go through the table;
- the contract of a function or a realization, as far as no code states it: admitted input ("every step exactly once,
  in step order"), a guarantee to callers, a declared correspondence;
- a section banner (`// ==== ... ====`) that divides a file, such as Construction, Transitions and Queries;
- a warning at a line that a reader would otherwise "fix" wrongly, such as an external constraint, with a link to its
  home or source;
- replaceable only by an abstraction that isn't worth its cost;
- waiting for a missing home or the developer's decision: report it.

Where comment and code disagree, keep both and ask the developer which is meant.

**Done** when every comment in the code you wrote or were asked to review matches an exception, everything waiting is
reported, and no test expectation changed because a comment was removed or replaced.

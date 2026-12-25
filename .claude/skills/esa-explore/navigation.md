# funkysnakes navigation

## Glossary

`GLOSSARY.md` says what the words mean, not who decides. Query it from the repository root:

```bash
python3 .claude/skills/glossary-bootstrap/glossary.py names Domain        # the domain terms, by topic
python3 .claude/skills/glossary-bootstrap/glossary.py lookup <term> ...   # also ESA terms, identifiers and words to avoid
```

## Owner statements and structure

The ESA model answers from the code (setup once: `tools/esa_model/README.md`). Run from the repository root:

```bash
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py semantic-artifacts  # every owner and the Domain Applications, boundaries: role, scope, location, statement
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py context <semantic-artifact>  # statement, dependencies both ways, composition sites
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py deps <semantic-artifact> [--reverse] [--evidence]
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py sites <semantic-artifact> [--types]
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py calltree <semantic-artifact or function> [--depth n]  # signatures level by level
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py tests <semantic-artifact>  # names of its tests
```

The skill's queries map to these commands: the statement listing is `semantic-artifacts`, the context query `context`,
the composition sites `sites`, the reverse dependency query `deps --reverse`, the call tree query `calltree` and the
test names query `tests`. In `context` and `sites`, `NEXT` lines name where to continue when the Domain Application does
not use an owner directly, in `tests` the artifacts that use an owner without a test file; a short name that two scopes
share needs a leading `::` for classic snake, e.g. `::scoring_policy`.

Each reference has a kind: `call`, `value` (a constant, field or function used without calling it), `type` (a type
named) or `state` (a `State` field that holds the other's state). `deps --evidence` lists every reference with its
`file:line` instead of the first, for the locations in the owner report; `sites --types` adds the places that only
name an owner's types and the `State` fields that hold its state, for what the Domain Application holds of an owner
rather than calls.

`calltree` ends at functions of other owners; run it on one of them, e.g. `round_authority::observeStep`, to go on. The
labels in the answers of `calltree` and `tests` are explained under "Use" in `tools/esa_model/README.md`.

Without the model's venv, this prints the statements of the owners named `*_authority` or `*_policy`:

```bash
for f in semantic_artifacts/include/{domain,platform}/*/*_{authority,policy}.hpp; do printf '%s: ' "${f#semantic_artifacts/include/}"; awk '/^\/\*\*/{p=1; next} p && /^ \*\/?$/{exit} p{sub(/^ \* (@brief )?/,""); printf "%s%s", sep, $0; sep=" "} END{print ""}' "$f"; done
```

## What the model does not show

| What | Where |
|---|---|
| Source and tests of an owner | `semantic_artifacts/src/.../<owner>.cpp`; `tests/test_orbital_<owner>.cpp`, for classic snake and the common owners `tests/test_<owner>.cpp` |
| Conditions and order within a function | its body, at the location `calltree` gives; `*_mechanics.hpp` is plumbing only, never an answer |
| Rules outside every semantic artifact | `semantic_artifacts/src/domain/common/game_logic.cpp`: collision, food and movement rules both arenas call; `calltree` shows these calls, the other queries drop the references |

### Orbital Orders

- **Shared vocabulary:** `order.hpp`, `arena_events.hpp` and `identities.hpp` in
  `semantic_artifacts/include/domain/orbital/`.
- **Realization:** `realizations/orbital_loopback/README.md`, which routes to the headers of the host and phone
  compositions (`realizations/orbital_placements/`), the timing contract and the declared correspondence with the
  Domain Application (`realizations/orbital_conformance/`).
- **Histories:** `tests/test_orbital_game_domain_application.cpp`; `./build/orbital_domain_runner` prints traces.

### Classic snake

- **Map:** `docs/esa_classic_game.md`: why the owners are cut as they are, and the behaviors pinned as-is pending a
  rule decision.

## Not owners

Front ends (`src/orbital_{frame,view,controls,snake}.cpp`, the classic snake's actors in `src/` and `include/snake/`)
and the realizations' compositions carry out the owners' answers; they decide nothing.

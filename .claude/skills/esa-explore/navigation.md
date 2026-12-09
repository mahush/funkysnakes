# funkysnakes navigation

## Owner statements and structure

The ESA model answers from the code (setup once: `tools/esa_model/README.md`). Run from the repository root:

```bash
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py semantic-artifacts  # every owner and the Domain Applications, boundaries: role, scope, location, statement
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py context <semantic-artifact>  # statement, dependencies both ways, composition sites
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py deps <semantic-artifact> [--reverse] [--evidence]
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py sites <semantic-artifact> [--types]
```

The skill's queries map to these commands: the statement listing is `semantic-artifacts`, the context query
`context`, the composition sites `sites` and the reverse dependency query `deps --reverse`. In `context` and `sites`,
`NEXT` lines name where to continue when the Domain Application does not use an owner directly; a short name that two
scopes share needs a leading `::` for classic snake, e.g. `::scoring_policy`.

Each reference has a kind: `call`, `value` (a constant, field or function used without calling it), `type` (a type
named) or `state` (a `State` field that holds the other's state). `deps --evidence` lists every reference with its
`file:line` instead of the first, for the locations in the owner report; `sites --types` adds the places that only
name an owner's types and the `State` fields that hold its state, for what the Domain Application holds of an owner
rather than calls.

Without the model's venv, this prints the statements of the owners named `*_authority` or `*_policy`:

```bash
for f in semantic_artifacts/include/{domain,platform}/*/*_{authority,policy}.hpp; do printf '%s: ' "${f#semantic_artifacts/include/}"; awk '/^\/\*\*/{p=1; next} p && /^ \*\/?$/{exit} p{sub(/^ \* (@brief )?/,""); printf "%s%s", sep, $0; sep=" "} END{print ""}' "$f"; done
```

## Where things are

| What | Where |
|---|---|
| Owner contracts and rule statements | `semantic_artifacts/include/{domain,platform}/<scope>/*_{authority,policy}.hpp` |
| How an owner reaches its answers | `semantic_artifacts/src/.../<owner>.cpp`; `*_mechanics.hpp` beside it is plumbing only, never an answer |
| Owner tests | `tests/test_<scope>_<owner>.cpp`, e.g. `tests/test_orbital_round_authority.cpp` |

### Orbital Orders

- **Entry:** `semantic_artifacts/include/domain/orbital/orbital_game_domain_application.hpp`: the owners and the
  declared step sequence.
- **Boundary and execution interface:** `game_boundary.hpp`, `game_execution_interface.hpp`, same directory.
- **Shared vocabulary:** `order.hpp`, `arena_events.hpp`, `identities.hpp`, same directory.
- **Platform owners:** `semantic_artifacts/include/platform/orbital/`.
- **Realization:** `realizations/orbital_loopback/README.md`, which routes to the headers of the host and phone
  compositions, the timing contract and the declared correspondence with the Domain Application.
- **Histories:** `tests/test_orbital_game_domain_application.cpp`; `./build/orbital_domain_runner` prints traces.

### Classic snake

- **Map:** `docs/esa_classic_game.md`: the owners, including nested ones not named `*_authority`
  (`domain/common/snake_model.hpp`, `domain/classic/direction_command_filter.hpp`), and the behaviors pinned as-is
  pending a rule decision.
- **Entry:** `semantic_artifacts/include/domain/classic/classic_game_domain_application.hpp`.
- **Shared with Orbital:** `semantic_artifacts/include/domain/common/`: snake body, growth and collision rules.

## Not owners

Front ends (`src/orbital_{frame,view,controls,snake}.cpp`, the classic snake's actors in `src/` and `include/snake/`)
and the realizations' compositions carry out the owners' answers; they decide nothing.

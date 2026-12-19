# ESA model

Answers structural questions about the semantic artifacts from the code: which there are, and which resolved
references connect them. The semantic artifacts are the owners, Domain Applications, boundaries and execution
interfaces; they come from the `@esa role` declarations in their headers (see the `esa` skill), the
references from libclang over the translation units of `semantic_artifacts/`.

## Setup

Once, from the repository root, after a CMake configure has written `build/compile_commands.json`:

```bash
python3 -m venv tools/esa_model/.venv
tools/esa_model/.venv/bin/pip install -r tools/esa_model/requirements.txt
```

The venv provides the Python bindings. The model loads a system libclang instead of the one bundled with the bindings,
which is older than the macOS SDK's C++ headers and lacks clang's builtin headers. On macOS it takes the one of the
Command Line Tools or Xcode; elsewhere the newest LLVM one from `llvm-config --libdir` or `/usr/lib/llvm-*/lib`, a path
not yet tried on Linux. An LLVM libclang older than the bindings (18) lacks functions they call and is passed over. Set
`ESA_MODEL_LIBCLANG` to the path of a `libclang` library to choose another one.

## Use

```bash
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py semantic-artifacts
```

| Command | Answers |
|---|---|
| `deps <semantic-artifact> [--reverse] [--evidence]` | The semantic artifacts it references, or with `--reverse` those that reference it, with the relation the two roles give, reference counts by kind (call, value, type, or state for a field of its `State` whose type comes from the other) and the first location; `--evidence` lists every reference. |
| `sites <semantic-artifact> [--types]` | Where a Domain Application uses it: location, the nearest enclosing function or class, and the call or value referenced; `--types` adds places that only name one of its types, and `State` fields that hold its state. Without sites, `NEXT` names the semantic artifacts through which it is reached. |
| `context <semantic-artifact>` | One compact view: role, scope, location and statement, its dependencies in both directions, and its composition sites or `NEXT` hints. |
| `semantic-artifacts` | Every semantic artifact: role, scope, id, location and statement. Lists any namespace that lacks a role. |

The first run extracts the facts into `build/esa_model/` (a few seconds, in parallel). Later runs parse only the
translation units again that read a changed file or are compiled with other arguments, and reuse the merged
`facts.json` while nothing changed. A translation unit reads its source and every file of the repository it includes,
fetched dependencies among them. `esa_model.py --refresh <command>` extracts everything again; the flag goes before the
command.

Semantic artifacts are named by their namespace below `snake`, e.g. `orbital::round_authority`; a unique last segment such as
`round_authority` works too. A leading `::` names one directly below `snake`, e.g. `::scoring_policy` for classic snake's
Scoring Policy beside `orbital::scoring_policy`.

## Limits

- A relation follows from the roles at both ends: a Domain Application composes owners and exposes its boundary and
  execution interface, an Authority applies a Policy, a Policy builds on a Policy. An Authority nests another when a
  field of its `State` holds the other's `State` (or, for an Authority that declares none, such as the Snake Authority,
  one of its types); any other reference between Authorities is a plain reference, worth a
  look in review.
- References are static and resolved by libclang. A missing reference is no proof of absence; references inside
  templates that are never instantiated and in macros may be missing.
- The queries about semantic artifacts use the translation units of `semantic_artifacts/` only, not the realizations,
  front ends or tests. The facts about functions and their calls cover all of them.

## Tests

```bash
tools/esa_model/.venv/bin/python -m unittest discover tools/esa_model
```

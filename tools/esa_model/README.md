# ESA model

Answers structural questions about the semantic artifacts from the code: which there are, which resolved references
connect them, what their functions call, and which tests describe them. The semantic artifacts are the owners, Domain
Applications, boundaries and execution interfaces; they come from the `@esa role` declarations in their headers (see the
`esa` skill), the references and calls from libclang over the translation units of the build.

## Purpose

The model tells an agent **what to read**, not what the code means. An owner's header, source and tests together reach
15,000 tokens; a query names the one function or the few tests that settle a question for a few hundred. It pays off for
large owners and for questions across several of them. `CLAUDE.md` says which query answers which question, and when to
read directly instead.

## Setup

Once, from the repository root, after a CMake configure has written `build/compile_commands.json`:

```bash
python3 -m venv tools/esa_model/.venv
tools/esa_model/.venv/bin/pip install -r tools/esa_model/requirements.txt
```

The venv provides the Python bindings. The model loads a system libclang instead of the one bundled with the bindings,
which is older than the macOS SDK's C++ headers and lacks clang's builtin headers. On macOS it takes the one of the
Command Line Tools or Xcode; elsewhere the newest LLVM one from `llvm-config --libdir` or `/usr/lib/llvm-*/lib`. On
Ubuntu, `libclang1-18` provides it and `libclang-common-18-dev` clang's builtin headers, as in the CI job `esa-model`.
An LLVM libclang older than the bindings (18) lacks functions they call and is passed over. Set `ESA_MODEL_LIBCLANG` to
the path of a `libclang` library to choose another one.

## Use

```bash
tools/esa_model/.venv/bin/python tools/esa_model/esa_model.py semantic-artifacts
```

| Command | Answers |
|---|---|
| `deps <semantic-artifact> [--reverse] [--evidence]` | The semantic artifacts it references, or with `--reverse` those that reference it, with the relation the two roles give, reference counts by kind (call, value, type, or state for a field of its `State` whose type comes from the other) and the first location; `--evidence` lists every reference. With `--reverse`, `OUTSIDE` names the files of realizations and front ends that call its functions or pass them on, with the number of functions used. |
| `sites <semantic-artifact> [--types]` | Where a Domain Application uses it: location, the nearest enclosing function or class, and the call or value referenced; `--types` adds places that only name one of its types, and `State` fields that hold its state. Without sites, `NEXT` names the semantic artifacts through which it is reached. |
| `context <semantic-artifact>` | One compact view: role, scope, location and statement, its dependencies in both directions, and its composition sites or `NEXT` hints. |
| `calltree <function or semantic-artifact> [--depth n] [--max-tokens n]` | The signature of a function and of what it calls, level by level (default one level); for a semantic artifact, all its public functions. `passes` marks a function handed on rather than called, `UNRESOLVED` a call through a callback or among overloads in a template, with its source line, and `+n calls` the direct calls not shown there, be it for the depth, because the tree ends there or because the function is expanded elsewhere in it. The tree ends at functions of other semantic artifacts, where asking for one of them goes on, and at the domain-free helpers of `include/`. |
| `tests <semantic-artifact> [--max-tokens n]` | The names and lines of the tests in its own test file, an index of its behavior, and per other file the number of tests that reach it (`ELSEWHERE`). Without a test file of its own, `NEXT` names the semantic artifacts that use it. |
| `semantic-artifacts` | Every semantic artifact: role, scope, id, location and statement. Lists any namespace that lacks a role. |

The first run extracts the facts into `build/esa_model/` (a few seconds, in parallel). Later runs parse only the
translation units again that read a changed file or are compiled with other arguments, and reuse the merged
`facts.json` while nothing changed. A translation unit reads its source and every file of the repository it includes,
fetched dependencies among them. `esa_model.py --refresh <command>` extracts everything again; the flag goes before the
command.

`calltree` and `tests` keep to a rough size limit, 2,000 tokens by default, and say under `OMITTED` what they left out;
`calltree` drops the deepest levels first. Its locations use file names, the `FILE` lines give their paths. `HEAD` names
the revision of the checkout the answer holds for, `NOT-PARSED` a file whose functions and calls may be missing. A
function is named by a qualified name or a unique end of one, such as `round_authority::observeStep`; overloads are
shown together.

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
- `deps`, `sites` and `context` relate semantic artifacts only. Realizations and front ends appear in the `OUTSIDE` lines
  of `deps --reverse`, and only where they use functions: search for uses of an owner's types and constants. `calltree`
  and `tests` cover the whole project.
- `calltree` shows which functions are called, not conditions, repetition or state invariants. A call of a virtual
  function names its declaration, not the implementations behind it.
- `tests` finds an owner's tests by its file name: `tests/test_orbital_<owner>.cpp` below `orbital::`, `tests/test_<owner>.cpp`
  directly below `snake`. A test elsewhere counts when its body
  calls the owner, directly or through helpers in `tests/`; calls through realizations or a fixture's construction do not.

## Tests

```bash
tools/esa_model/.venv/bin/python -m unittest discover tools/esa_model
```

# The checks clang-tidy runs

`.clang-tidy` lists the families it keeps instead of enabling `*` and excluding what does not fit. With `*`, the
clang-tidy of LLVM 22 reported 3,036 distinct findings in the 59 sources of `src/`, `semantic_artifacts/` and
`realizations/` and their headers (2026-12-28), most of them from checks that contradict the code or its conventions.

## Kept

- `bugprone`, `cppcoreguidelines`, `misc`, `modernize`, `performance`, `readability`, `concurrency`, `portability` and
  `clang-analyzer`, without the checks listed under Dropped.
- From families that are dropped as a whole, the checks that find something no kept check finds:
  `google-explicit-constructor`, `hicpp-signed-bitwise`, `hicpp-multiway-paths-covered` and `cert-err33-c`.

## Dropped

| Checks | Why |
|---|---|
| `llvm-*`, `altera-*`, `fuchsia-*`, `google-*`, `hicpp-*`, `android-*`, `abseil-*`, `boost-*`, `cert-*` | Conventions of other projects, platforms or libraries; the useful rest repeats kept checks under other names |
| `portability-avoid-pragma-once`, `llvm-header-guard`, `llvm-prefer-static-over-anonymous-namespace` | Contradict the `cpp-style` skill, which prefers `#pragma once` and unnamed namespaces |
| `modernize-concat-nested-namespaces`, `misc-no-recursion` | Contradict the code: nested namespaces and recursion are kept on purpose |
| `misc-include-cleaner` | libc++ on macOS and libstdc++ in CI spread symbols over different headers, so the two disagree |
| `cppcoreguidelines-avoid-magic-numbers` and `readability-magic-numbers` (131 findings), `cppcoreguidelines-pro-bounds-avoid-unchecked-container-access` (85), `cppcoreguidelines-pro-bounds-pointer-arithmetic`, `cppcoreguidelines-avoid-const-or-ref-data-members`, `misc-non-private-member-variables-in-classes`, `readability-identifier-length`, `modernize-use-trailing-return-type`, `modernize-use-nodiscard`, `performance-enum-size`, `bugprone-easily-swappable-parameters` | Noise for this code |
| `bugprone-unchecked-optional-access` | The compositions and Domain Applications keep owner states in optionals that their phase guarantees; `.value()` or checks at 52 sites would add noise, not safety |
| `cppcoreguidelines-missing-std-forward` | `cpp-style` takes callables as forwarding references and calls them repeatedly, which must not forward them |
| `performance-inefficient-string-concatenation` | It flags text for reports and output that is not hot, where `+=` chains read worse |
| `modernize-use-string-view` | Callers build these texts into messages; a `std::string_view` cannot be concatenated in C++17 |
| `readability-trivial-switch` | A switch over an enum makes the compiler flag a new value that is not handled; an if would not |
| `readability-redundant-parentheses` | The parentheses in `state.*(get_member<I>::template value<Members...>())` spell out the precedence of `.*` |

## Options

- Naming follows `cpp-style`: the trailing `_` only on private and protected members, and the `over_`, `view_` and
  `with_` functions of the `functional-programming` skill exempt from camelCase. The tags and type traits of
  `generic_lens.hpp` keep the standard library's snake_case names in place, by `NOLINTBEGIN`.
- `performance-move-const-arg` accepts moving a trivially copyable state, as the successor style moves every state.
- `bugprone-exception-escape` lets exceptions of exhausted memory or container size escape, and exceptions leave `main`.
- `cppcoreguidelines-special-member-functions` lets an interface declare only its destructor, and a class that
  deletes copying leave its moves undeclared.
- `cppcoreguidelines-avoid-non-const-global-variables` accepts globals with internal linkage.
- `bugprone-use-after-move` stays, although it takes the successor idiom
  `std::tie(state, observations) = f(std::move(state), …)` in loops for a use after move; those lines carry
  `NOLINTNEXTLINE`.
- `WarningsAsErrors` leaves out `clang-tidy-config`, as the `.clang-tidy` of a dependency holds invalid values;
  `tools/lint` checks the project's own configuration instead.

## Version

`tools/lint` and CI use the clang-tidy of LLVM 23, the clang that CI builds with; versions differ in their checks.
LLVM 22 cannot compile `lens` of `generic_lens.hpp` against libstdc++, which CI uses, while clang 23 and GCC 16 can.
On macOS, `tools/lint` passes Apple's SDK, which the build compiler uses. From Nix (`llvmPackages_23.clang-tools`) it
takes the clang-tidy the wrapper wraps, as the wrapper adds a libc++ of its own that finds its C headers only through
`SDKROOT`.

# Tests run through ctest, behind tools/build

`tools/build --test [ctest option...]` is the one way to run the tests of `build/`. The script decides how they run:
after a successful build of everything, in parallel, with short output. ctest and the labels in `CMakeLists.txt` decide
which run, so a new suite needs a registration and at most a label, and no code in the script.

## Measurement

`test_snake`, 756 tests, debug build on a Mac with 14 CPUs (2026-12-29):

| Run | Time | CPU time |
|---|---|---|
| directly, one process | 5.0 s | 4.7 s |
| `ctest -j14`, a process per test | 2.3 s | 28 s |
| `ctest -j1` | 21.8 s | 21.4 s |

A process per test costs about 22 ms, which parallel runs more than make up for on this machine; with few CPUs the
direct run is faster. None of 40 runs through ctest failed, half of them with 28 jobs. The tests of real timers also
passed 20 of 20 runs beside 28 busy processes.

## Consequences

- A crashing test is named instead of ending the run.
- `--test` takes no build targets: tests of the executables left out would run on old binaries.
- The real-time conformance runs need an idle machine, so they run only when an option names their label.
- The ESA model's unittests are one test, skipped without their virtual environment. ctest hides the output of a passing
  test, so the reason of a single skipped unittest shows only when they are run directly.

## Rejected

- An option per suite, as before: every suite needs code in the script.
- ctest without the script: it does not build, so it can test old binaries, and it prints two lines per passing test.
- CMake presets: they can chain build and tests, but neither pick out the first build error nor leave out only the
  passing tests.

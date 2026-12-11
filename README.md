# Markettick: NASDAQ Market Data Parser with Latency Monitoring

NASDAQ TotalView-ITCH 5.0 market data parser with latency monitoring, in C++20.

A feed simulator replays historical ITCH data paced by its real exchange timestamps. A parser decodes
each message, a lock-free SPSC ring buffer hands events to a consumer thread, and a monitor measures
per-stage and end-to-end latency. See [plan.md](plan.md) for the full design.

> **Status:** scaffolding. The core components (ring buffer, mutex queue, parser, latency recorder and
> monitor, statistics) are stubs marked `TODO(naman)`.

## Building

Requirements: CMake ≥ 3.24, Ninja, and a C++20 compiler (GCC ≥ 13 or Clang ≥ 16, including Apple clang).
On macOS: `brew install cmake ninja`.

```sh
cmake --preset debug          # configure (GoogleTest is downloaded automatically)
cmake --build --preset debug  # build
ctest --preset debug          # run tests
```

| Preset | Use |
|---|---|
| `debug` | Day-to-day development |
| `release` | Optimized with debug info (`RelWithDebInfo`), for profiling with `perf` |
| `bench` | Fully optimized with `-march=native`, no tests, for reported numbers |
| `asan` | AddressSanitizer + UndefinedBehaviorSanitizer |
| `tsan` | ThreadSanitizer, for the ring buffer and pipeline |

Each preset builds into `build/<preset>/`. Add `-DMARKETTICK_WERROR=ON` to treat warnings as errors (CI does).

## Linux via Docker

CI runs on Ubuntu 24.04 with GCC and Clang. To build and test in the same environment from macOS:

```sh
scripts/dev-shell.sh                      # shell in the container, repo mounted at /src
scripts/dev-shell.sh bash -c "cmake --preset tsan && cmake --build --preset tsan && ctest --preset tsan"
```

macOS and the container both write to `build/<preset>/`; delete it (or use a different preset) when
switching between them. Docker is for building and testing only. Reported benchmark numbers come
from a bare-metal Linux machine (plan.md section 7.1).

## Tests

Tests use GoogleTest, one executable per component in `tests/`. Starter tests for unimplemented
components are prefixed `DISABLED_`, so they're compiled but skipped. Remove the prefix as you
implement each piece, or run them early with:

```sh
./build/debug/tests/test_queues --gtest_also_run_disabled_tests
```

## Data

See [data/README.md](data/README.md) for downloading a NASDAQ ITCH sample day. Data files are git-ignored.

## Layout

```
include/markettick/   interfaces: Event, RawMessage, queue concept, components
src/                  implementations (queue is header-only)
tests/                GoogleTest suites
docker/               Linux dev image
scripts/              helper scripts
data/                 ITCH files (git-ignored)
```

# Personal Notes

## AI Usage

Claude's going to handle planning and setup tasks that will help
accelerate me into the core components of the project. Fleshing
out details within the scope I outlined, setting up the 
repository structure, building a simulator of the market based on
historical data to replace the need for an actual market API are all
rather long setup tasks that don't get me much exposure or learning
value, so I'm delegating them to AI.

The core components, which are the parser, live latency monitoring
and the data structures powering it, and latency statistics
calculations are what I'm primarily interested in for this project, 
so those will all be done my me the old-fashioned way.

# Markettick: NASDAQ Market Data Parser with Latency Monitoring

NASDAQ TotalView-ITCH 5.0 market data parser with latency monitoring, in C++20.

A feed simulator replays historical ITCH data paced by its real exchange timestamps. A parser decodes
each message, a lock-free SPSC ring buffer hands events to a consumer thread, and a monitor measures
per-stage and end-to-end latency. See [plan.md](plan.md) for the full design and
[design.md](design.md) for the reasoning behind the implementation choices.

> **Status:** the whole pipeline is implemented and tested: parser, both queues, latency monitor and
> statistics. Next are the benchmarks on bare-metal Linux ([benchmarks.md](benchmarks.md)), so there are no
> performance results here yet.

## How it works

```
producer thread                                              consumer thread
feed simulator ──▶ ITCH parser ──▶ try_push ──▶ [ queue ] ──▶ try_pop ──▶ latency monitor ──▶ report
      T0            T1      T2        T3                         T4
```

| Component | Implementation |
|---|---|
| **ITCH parser** (`itch_parser`) | Decodes `S`, `A`, `E`, `X` and `D` messages into a fixed-size, trivially copyable `Event`, with the payload in a `std::variant`. A supported message with the wrong length is rejected as malformed before any field is read. Other types are counted and skipped. |
| **SPSC ring buffer** (`spsc_ring_buffer.hpp`) | Lock-free, with acquire/release atomics. Capacity is a power of two chosen at construction, and storage is allocated once. The two indices sit 128 bytes apart to avoid false sharing; a template parameter turns that off for comparison (`--queue spsc-shared`). |
| **Mutex queue** (`mutex_queue.hpp`) | The same ring design and interface, guarded by a `std::mutex`. This is the baseline to compare against. |
| **Latency monitor** (`latency_monitor`) | Runs on the consumer thread for every event. Records four intervals, counts gaps in the sequence numbers, and tracks queue occupancy, without allocating. |
| **Latency recorder** (`latency_recorder`) | A preallocated sample buffer. The monitor owns one per interval. Once full, it counts further samples as dropped instead of growing. |
| **Statistics** (`latency_stats`) | After the run, computes min, max, mean, standard deviation, and exact nearest-rank percentiles up to p99.99. |

The four intervals are parse (T2 - T1), publish (T3 - T2), queue (T4 - T3), and end-to-end (T4 - T0). T3 is
taken just before the push that succeeds, so time spent waiting on a full queue counts as publish
latency, not queue latency.

## Building

Requirements: CMake ≥ 3.24, Ninja, and a C++20 compiler (GCC ≥ 13 or Clang ≥ 16, including Apple clang).
On macOS: `brew install cmake ninja`.

```sh
cmake --preset debug          # configure (GoogleTest is downloaded automatically)
cmake --build --preset debug  # build
ctest --preset debug          # run tests
```

Offline, or where GitHub downloads are blocked, install GoogleTest (`brew install googletest`, or
`apt install libgtest-dev libgmock-dev`) and add `-DMARKETTICK_USE_SYSTEM_GTEST=ON` to the configure step.

The tools (`itch-tool`, `markettick`) are built by every preset. The examples below use the
optimized `release` build, since replay speed and latency numbers from a `debug` build are not
meaningful. Build it once alongside your debug build:

```sh
cmake --preset release && cmake --build --preset release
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

Tests use GoogleTest, one executable per component in `tests/`. The queue tests run against both queues
and include a two-thread transfer test. To run one suite, or part of one:

```sh
./build/debug/tests/test_latency_monitor
./build/debug/tests/test_queues --gtest_filter='*TwoThreads*'
```

The tests in `test_real_data` are skipped unless a real ITCH file is available (see [Data](#data)).

## Data

See [data/README.md](data/README.md) for downloading a NASDAQ ITCH sample day. Data files are git-ignored.

CI has no market data, so its tests run on synthetic messages. `check_real_data.sh` runs what CI
runs against a real file: for each CI preset (`release`, `asan`, `tsan`) it builds with `-Werror` and
runs the full `ctest` suite with the real-data tests switched on.

```sh
scripts/check_real_data.sh data/07302019.NASDAQ_ITCH50                        # your compiler, ~minutes
scripts/check_real_data.sh data/07302019.NASDAQ_ITCH50 --docker               # + GCC and Clang on Linux
scripts/check_real_data.sh data/07302019.NASDAQ_ITCH50 --start 09:30 --end 10:00
scripts/check_real_data.sh data/07302019.NASDAQ_ITCH50 --full                 # whole file for every preset
```

`release` reads the whole file; `asan` and `tsan` read a slice of the window (default 09:30-09:35,
plus the day's S/R preamble), since sanitizers make a full-day scan slow. The real-data tests check
framing, message types, timestamp order, windowed replay, slicing and paced replay, that the parser
handles every message in the window, and that the full pipeline runs on real data with both queues. Builds go to `build/realdata-*/`.

## Feed simulator and itch-tool

`FeedSimulator` (`include/markettick/feed_simulator.hpp`) replays a memory-mapped ITCH file as a live
feed: `next()` busy-waits until each message's original timestamp comes due (scaled by `speed`),
stamps T0, and returns the raw message. It also supports an unpaced mode, a time window, a message
limit, and a cap on long gaps. See plan.md section 3.0.

`itch-tool` uses the same code from the command line (build the `release` preset first, see
[Building](#building)):

```sh
B=build/release/itch-tool
$B info   data/07302019.NASDAQ_ITCH50                    # counts by type, time range, tail check
$B slice  data/07302019.NASDAQ_ITCH50 data/open5m.itch \
          --start 09:30 --end 09:35                       # keeps S/R messages from earlier too
$B replay data/open5m.itch --speed 1 --max-gap 1000       # simulator only: rate and pacing lag
$B replay data/open5m.itch --speed max                     # unpaced
```

Always pass `--max-gap` (milliseconds) when replaying a slice at a real speed. A slice keeps the
day's S/R messages from before 04:00, and without a cap the replay waits, in real time, through
the hours between them and the window (about 6.5 hours for a 09:30 slice) before the first order.

Pacing lag (how late each message is released compared with its schedule) shows how precisely this
machine can replay. Expect it to be noisy on macOS and in Docker.

## Running the pipeline

`markettick` runs the whole pipeline on an ITCH file and prints latency percentiles per stage,
throughput, and queue statistics. Use the `release` build here, or `bench` on the benchmark machine;
`debug` numbers are not meaningful.

```sh
M=build/release/markettick
$M data/open5m.itch --speed max --label spsc-max          # throughput: unpaced
$M data/open5m.itch --speed 1 --max-gap 1000 --label spsc-1x \
   --csv results/summary.csv --samples results/spsc-1x.csv  # latency: paced, save results
$M data/open5m.itch --speed 1 --max-gap 1000 --queue mutex --label mutex-1x \
   --csv results/summary.csv --samples results/mutex-1x.csv  # same, with the mutex queue
$M data/open5m.itch --queue mutex --capacity 1024 --on-full drop --producer-cpu 2 --consumer-cpu 3
```

`--queue` takes `spsc` (the default), `spsc-shared` (the same ring buffer without the padding between its
indices), or `mutex`. `--on-full` sets what the producer does when the queue is full: `spin` (the
default) retries until there is space, and `drop` discards the event.

Run `markettick --help` for every option. `--csv` appends one row per run (every setting plus every
statistic), so a single file collects all variants of an experiment. `--samples` writes raw
per-event latencies for the distribution plots. `results/` is created if it doesn't exist.
`--producer-cpu` and `--consumer-cpu` pin threads on Linux only; the report warns if a thread could not
be pinned. `--consumer-work NS` keeps the consumer busy for NS extra nanoseconds per event, to make it
slower than the producer.

## Plots, experiments, and profiling

The plots need pandas and matplotlib. On macOS, Homebrew's Python refuses a global `pip install`,
so use a virtual environment (`.venv/` is git-ignored):

```sh
python3 -m venv .venv && source .venv/bin/activate && pip install pandas matplotlib
scripts/plot_latency.py compare results/summary.csv -o compare.png      # p50/p99/p99.9 per run
scripts/plot_latency.py pctl results/spsc-1x.csv results/mutex-1x.csv -o pctl.png   # tail latency
scripts/plot_latency.py hist results/spsc-1x.csv -o hist.png            # log-scale histogram

scripts/experiments/exp1_queue_compare.sh data/open5m.itch --max-gap 1000   # experiment 1, end to end
MARKETTICK_BIN=build/release/markettick \
  scripts/experiments/exp1_queue_compare.sh data/open5m.itch --max-gap 1000   # same, without a bench build
scripts/perf_stat.sh spsc -- data/open5m.itch --speed max               # perf counters (Linux)
```

`exp1_queue_compare.sh` runs `build/bench/markettick` unless `MARKETTICK_BIN` says otherwise, and
passes extra arguments on to every run. It is a template for the other experiments in plan.md section 6: same input,
one variable changed, each run labelled. Benchmark with the `bench` preset on bare-metal Linux;
results go to `results/` (git-ignored).

Record the final numbers in [benchmarks.md](benchmarks.md), which has a blank table and the commands to
run for each experiment.

## Layout

```
include/markettick/   interfaces: Event, RawMessage, queue concept, components
src/                  implementations (the queues are header-only)
apps/                 the markettick and itch-tool command-line programs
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
so those will all be done by me the old-fashioned way.

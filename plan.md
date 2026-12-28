# Markettick: Low-Latency Market Data Ingestion and Monitoring

## 1. Project Overview

**Markettick** is a C++20 market data ingestion and latency monitoring system. It parses binary market data messages, transfers decoded events between producer and consumer threads using a custom single-producer/single-consumer (SPSC) ring buffer, and measures the latency and throughput of the resulting pipeline.

The project demonstrates practical systems programming skills relevant to low-latency trading infrastructure:

- Binary protocol parsing and data representation.
- C++ memory management and object lifetimes.
- Lock-free data structures and atomic memory ordering.
- CPU cache behavior and false sharing.
- Concurrent producer-consumer architectures.
- Performance measurement, profiling, and optimization.
- Linux systems programming and benchmarking.

Live exchange feeds are paywalled, so the initial implementation replays historical NASDAQ TotalView-ITCH 5.0 data through a **feed simulator**: a mock market data API that releases each recorded message to the parser at the moment its original exchange timestamp says it arrived. To the parser, this behaves like a live feed.

## 2. Goals

The primary goals are:

1. Build a feed simulator that replays historical ITCH data paced by its real timestamps (with speed-up and as-fast-as-possible modes).
2. Implement a binary market data parser supporting a subset of the NASDAQ TotalView-ITCH protocol.
3. Implement a bounded, preallocated SPSC ring buffer using C++ atomics.
4. Build a producer-consumer pipeline connecting the parser and a monitoring component.
5. Instrument the pipeline to measure latency at individual stages and end-to-end.
6. Collect throughput, latency distribution, and queue utilization statistics.
<!-- 6. Benchmark the implementation under different configurations. -->
<!-- 7. Investigate performance bottlenecks using Linux profiling tools. -->
7. Document implementation decisions, correctness considerations, and experimental results.

The emphasis is on correctness, performance, and understanding the underlying systems concepts rather than protocol completeness or production readiness.

## 3. System Architecture

The system consists of a feed simulator plus three core pipeline components.

```
 producer thread                                      consumer thread
┌──────────────────┐   ┌──────────────┐   ┌──────┐   ┌──────────────────┐   ┌───────────┐
│ Feed simulator   │──▶│ ITCH parser  │──▶│ SPSC │──▶│ Latency monitor  │──▶│ Reporting │
│ (paced replay,   │   │ (decode,     │   │ ring │   │ (stamp T4, record│   │ (console, │
│  stamps T0)      │   │  T1, T2)     │   │ (T3) │   │  samples, stats) │   │  CSV)     │
└──────────────────┘   └──────────────┘   └──────┘   └──────────────────┘   └───────────┘
```

**Ownership.** The four core components, the SPSC ring buffer, the ITCH parser, the latency monitor, and the latency statistics calculations, are implemented by hand as the learning focus of the project. The supporting infrastructure (feed simulator, build and test setup, CLI runner, reporting and plotting, profiling scripts) is scaffolding around them.

### 3.0 Feed Simulator (Mock Market Data API)

Replays a historical ITCH file as if it were arriving live.

Input format: NASDAQ's historical ITCH files are a stream of messages, each preceded by a 2-byte big-endian length. Every ITCH 5.0 message carries a 6-byte big-endian timestamp (nanoseconds since midnight) at byte offset 5. The simulator reads only the length prefix and this timestamp; all other decoding is the parser's job.

Responsibilities:
- Load the (decompressed) data file, or a slice of it, into memory before the run so disk I/O never sits in the measured path.
- Frame messages using the length prefix and expose each one as a byte span.
- Pace delivery so that message *i* is released at `replay_start + (ts_i - ts_0) / speed`.
- Support pacing modes: real time (`--speed 1`), accelerated (`--speed N`), and unpaced (`--speed max`, as fast as possible, used for throughput experiments).
- Use a busy-wait on the monotonic clock for pacing; sleeping is too coarse at microsecond scale.
- Stamp T0 when a message is released, and record pacing lag (actual minus scheduled release) so a slow simulator can be distinguished from a slow pipeline.
- Optionally restrict replay to a time window (for example, 09:30 to 09:35) or a message-count limit.

The simulator runs on the producer thread and is pulled by the parser (`next()` returns the next message once it is due), so it adds no extra queue or thread.

A companion **slice tool** (`itch-tool slice`) cuts a small, valid file (whole messages only) out of a full-day file, for local runs, real-data checks, and benchmarks.

*Optional extension:* publish the replay over a UDP socket (MoldUDP64-style framing) so the parser reads from the network like a real feed handler.

### 3.1 Market Data Parser (Producer)

Responsible for decoding binary market data messages.

Responsibilities:
- Receive raw ITCH messages from the feed simulator.
- Parse supported message types.
- Validate message lengths. Field values are not checked.
- Decode binary fields into structured C++ representations.

The producer loop around the parser (`run_pipeline` in `pipeline.hpp`) takes the T1–T3 timestamps, assigns sequence numbers, and publishes events to the queue. Keeping that out of the parser means T1 and T2 bracket exactly the parse call.

The implementation supports a limited subset of ITCH message types sufficient to demonstrate binary parsing and event processing:

| Priority | Type | Message | Status |
|---|---|---|---|
| Required | `S` | System Event | Implemented |
| Required | `A` | Add Order (no MPID) | Implemented |
| Required | `E` | Order Executed | Implemented |
| Required | `X` | Order Cancel | Implemented |
| Required | `D` | Order Delete | Implemented |
| Stretch | `R` | Stock Directory (maps stock locate to symbol) | Not implemented |
| Stretch | `F` | Add Order with MPID | Not implemented |
| Stretch | `U` | Order Replace | Not implemented |
| Stretch | `P` | Trade (non-cross) | Not implemented |

Unsupported message types are skipped using their length and counted, not treated as errors.

### 3.2 SPSC Ring Buffer

A bounded, fixed-capacity circular buffer connecting the producer and consumer.

Implementation requirements:
- Fixed capacity, allocated during initialization.
- Single producer and single consumer.
- Atomic producer and consumer indices.
- Correct acquire/release memory ordering.
- Cache-line separation of frequently modified atomic indices, with a way to turn it off for experiment 2.
- No dynamic memory allocations during normal queue operations.
- Explicit handling of full and empty conditions.
- Correct construction, destruction, and object lifetime management.

The ring buffer is implemented independently of the market data parser.

A mutex-protected queue with the same interface serves as a performance baseline.

### 3.3 Latency Monitoring Consumer

Responsible for measuring pipeline performance on the consumer side. The consumer loop in `run_pipeline` pops each event, takes T4, and passes both to the monitor along with the current queue size.

Responsibilities:
- Calculate each event's latency for the four intervals in section 4, and record them.
- Track average and maximum queue occupancy.
- Detect missing events from gaps in the sequence numbers.
- Count events whose samples did not fit in the preallocated storage.
- Summarize the samples once the run is over.

Throughput comes from the event count and run duration. Queue-full and drop counts come from the producer, which also sees drops at the very end of a run that leave no sequence gap. The reporting code combines all of these.

The monitor does not allocate in its hot path, and leaves statistics and the average occupancy division until the run is over.

### 3.4 Interface Contracts

These boundaries let each core component be built and tested on its own.

- **Raw message** (simulator → parser): a non-owning byte span over one ITCH message, plus its exchange timestamp and T0.
- **Event** (parser → ring buffer → monitor): a fixed-size, trivially copyable struct holding the sequence number, stock locate, tracking number, exchange timestamp, the decoded fields for the supported types, and the T0–T3 timestamps. The decoded fields are a `std::variant`, so the message type is given by which alternative it holds rather than by a separate field. No pointers into the input buffer, no heap members.
- **Queue**: `bool try_push(const T&)`, `bool try_pop(T&)`, and an approximate size for occupancy stats. The SPSC ring buffer and the mutex baseline both satisfy this, expressed as a C++20 concept, so the pipeline is templated on the queue type and experiments can swap them with no other changes. Capacity is a power of two, fixed at construction.
- **Parser**: takes a raw message, fills an `Event`, and returns a result code (ok, unsupported type, malformed).
- **Latency recorder**: a preallocated sample buffer per measured interval, with a fixed sample capacity set before the run; no allocation while recording. Samples past the capacity are counted as dropped. The recorded samples are exposed as a read-only span.
- **Statistics**: a pure function from a read-only span of samples to a summary (min, mean, percentiles, max, standard deviation), so it can be unit-tested against known distributions. It sorts a copy, so the recorded samples stay in arrival order.

### 3.5 Reporting and Display

- **Console summary** at the end of each run: a table of latency percentiles for each stage and end-to-end, plus throughput, queue statistics, and pacing lag.
- **CSV output**: one summary row per run (for comparing experiments) and, optionally, raw per-event samples.
- **Plots**: a Python script (pandas and matplotlib) that reads the CSVs and draws latency histograms, percentile (CDF) curves on a log scale, and side-by-side experiment comparisons for the README.

## 4. Data Flow and Instrumentation

The architecture uses two threads within a single process.

The producer thread reads and parses market data, then publishes events to the ring buffer. The consumer thread retrieves events and records latency measurements.

Each event carries sufficient metadata to measure its journey through the pipeline.

### Timestamp Instrumentation

The following timestamps are recorded:

| Timestamp | Description |
|---|---|
| T0 | Feed simulator releases the message (input becomes available to the parser) |
| T1 | Parsing begins |
| T2 | Parsing completes |
| T3 | Event is published to the queue (taken immediately before the push that succeeds) |
| T4 | Event is consumed by the monitoring thread (taken immediately after the pop succeeds) |

T0–T3 travel inside the `Event`. T4 is passed to the monitor separately. When the queue is full and the producer spins, T3 is retaken before each attempt, so the wait counts as publishing latency and queue latency covers only time spent inside the queue.

The following latency measurements are calculated:

- **Parsing latency:** T2 - T1
- **Publishing latency:** T3 - T2
- **Queue latency:** T4 - T3
- **End-to-end pipeline latency:** T4 - T0

All timestamps come from the monotonic `std::chrono::steady_clock`, stored as `int64_t` nanoseconds. Reading the CPU timestamp counter directly (`rdtsc`) is a possible later experiment once the baseline works.

End-to-end latency is measured directly for each event rather than estimated by adding individual stage percentiles.

## 5. Performance Statistics

Latency measurement and tail latency analysis are central project goals.

### 5.1 Latency Distribution

The system will report:

- Minimum latency.
- Mean latency.
- Median (p50).
- p90.
- p99.
- p99.9.
- p99.99 (only meaningful with at least 10,000 samples; the console report says so when there are fewer).
- Maximum latency.
- Standard deviation (population).

Particular emphasis will be placed on p99 and p99.9 latency.

Individual latency samples are collected into preallocated storage, and exact empirical percentiles are calculated after the benchmark completes. Percentiles use the nearest-rank definition: pN is the ceil(N/100 × count)-th smallest sample, so every reported percentile is a latency that was actually measured.

### 5.2 Throughput

The system will report:

- Events processed per second.
- Bytes processed per second.
- Total events processed.
- Total benchmark duration.

### 5.3 Queue Statistics

The system will report:

- Average queue occupancy.
- Maximum queue occupancy.
- Number of queue-full events.
- Number of dropped events.
- Number of events successfully processed.

### 5.4 System-Level Statistics

Where practical, external profiling will collect the following. These require `perf` on a Linux machine with access to hardware counters (see Section 7.1):

- CPU utilization.
- Context switches.
- CPU migrations.
- Cache references and cache misses.
- Branch instructions and branch mispredictions.
- Instructions per cycle.
- Page faults.

## 6. Benchmarking and Experiments

A major deliverable is a reproducible benchmark suite that investigates how implementation choices affect throughput and latency.

Throughput experiments run the simulator unpaced (`--speed max`). Latency experiments run it paced, so the queue is not permanently saturated. All reported benchmark numbers come from a bare-metal Linux machine; numbers from macOS or Docker are for development only.

### Experiment 1: Mutex Queue vs. SPSC Ring Buffer

Compare the custom SPSC implementation against a mutex-protected queue.

Measure:
- Throughput.
- Median latency.
- p99 latency.
- p99.9 latency.

### Experiment 2: False Sharing

Compare ring buffer implementations with and without cache-line separation of producer and consumer indices (`--queue spsc` and `--queue spsc-shared`).

Investigate the effect on throughput and tail latency.

### Experiment 3: Ring Buffer Capacity

Test several buffer capacities.

Investigate how capacity affects:
- Queue occupancy.
- Throughput.
- Tail latency.
- Behavior under producer-consumer imbalance.

### Experiment 4: Producer-Consumer Imbalance

Gradually increase the producer's event rate relative to the consumer's processing rate.

Investigate:
- Queue saturation.
- Backpressure behavior.
- Queue-full events.
- Latency distribution as the queue fills.

### Experiment 5: Batch Processing

Compare publishing and consuming individual events against processing batches of events. The queues have no batched operations yet, so this needs an implementation first.

Investigate the tradeoff between throughput and individual-event latency.

### Experiment 6: CPU Affinity

Compare benchmark results with and without CPU affinity.

Investigate scheduling variability, CPU migrations, and latency consistency. Requires Linux (`--producer-cpu` and `--consumer-cpu` use `pthread_setaffinity_np`); pinning is a no-op on macOS.

## 7. Technologies and Tools

**Language and build system**
- C++20
- CMake, with presets for `debug`, `release`, `bench` (`-march=native`, no tests), `asan` (Address + UndefinedBehavior sanitizers), and `tsan`
- Compiled with both GCC and Clang

**Concurrency and memory management**
- `std::atomic`
- `std::thread`
- Custom SPSC ring buffer
- Preallocated memory

**Timing and benchmarking**
- `std::chrono::steady_clock`
- Custom latency instrumentation
- CSV benchmark output

**Linux performance tools**
- `perf stat`
- `perf record`
- `perf report`
- `taskset`

**Testing and correctness**
- GoogleTest for unit tests (fetched by CMake, nothing to install)
- Randomized tests where appropriate
- ThreadSanitizer
- AddressSanitizer
- UndefinedBehaviorSanitizer
- Google Benchmark for microbenchmarks (optional, benchmark phase)

**Continuous integration**
- GitHub Actions on Ubuntu: build and test the `release`, `asan`, and `tsan` presets with both GCC and Clang, on every pull request and every push to `main`

**Reporting**
- Python 3 with pandas and matplotlib for plots

### 7.1 Development Environment

| Phase | Where | Used for |
|---|---|---|
| Day-to-day development | macOS (Apple clang) | Editing, quick builds, unit tests |
| Linux build and test | Docker (Ubuntu 24.04, GCC and Clang) on the Mac | Matching the CI environment, sanitizers, Linux-only code paths |
| Benchmarking and profiling | Bare-metal x86-64 Linux machine (rented or spare, only during the benchmark phase) | All reported numbers, `perf`, `taskset`, CPU isolation |

Production trading systems run almost exclusively on Linux, so the benchmark phase deliberately uses Linux tooling. A Docker container on macOS runs inside a VM, which usually cannot reach hardware performance counters and has unrealistic scheduling, so it is not used for reported numbers. Code stays portable: Linux-only features (affinity, `perf`) sit behind small wrappers that compile to no-ops on macOS.

### 7.2 Market Data

- Source: NASDAQ's free historical TotalView-ITCH 5.0 files at <https://emi.nasdaq.com/ITCH/Nasdaq%20ITCH> (one full trading day per file, 3.5 to 18 GB gzipped).
- Default file: `07302019.NASDAQ_ITCH50.gz` (about 3.7 GB gzipped), one of the smallest full days.
- Specification: [Nasdaq TotalView-ITCH 5.0](https://nasdaqtrader.com/content/technicalsupport/specifications/dataproducts/NQTVITCHspecification.pdf).
- Data files live in `data/` and are never committed (`.gitignore`). Unit tests and CI use synthetic messages; `scripts/check_real_data.sh` runs the same suite plus extra checks against a real file.

### 7.3 Repository Layout

```
markettick/
├── CMakeLists.txt, CMakePresets.json
├── include/markettick/      # public headers: event, queue concept, parser, monitor, stats;
│                            #   queues (SPSC ring buffer, mutex queue) are header-only templates (core)
├── src/
│   ├── feed/                # feed simulator and slice tool
│   ├── parser/              # ITCH parser               (core)
│   ├── monitor/             # latency monitor, recorder  (core)
│   ├── stats/               # statistics calculations    (core)
│   ├── platform/            # CPU pinning (Linux only) and platform name for reports
│   └── report/              # console table and CSV output
├── apps/                    # markettick (pipeline runner), itch-tool (info, slice, replay)
├── tests/                   # GoogleTest suites per component
├── scripts/                 # plotting, perf helper, real-data checks, experiments/ (experiment 1 template;
│                            #   benchmarks.md has the commands for the others)
├── docker/                  # Linux dev container
├── data/                    # ITCH files (git-ignored)
└── .github/workflows/       # CI
```

## 8. Scope and Constraints

The initial implementation is intentionally limited to a two-week development period.

### Included in Scope

- Historical binary market data replay through a feed simulator paced by real timestamps.
- Subset of NASDAQ TotalView-ITCH message parsing.
- Single-producer/single-consumer architecture.
- Custom bounded SPSC ring buffer.
- Mutex-based baseline.
- Per-stage and end-to-end latency instrumentation.
- Latency distribution and throughput statistics.
- Queue utilization statistics.
- Reproducible benchmarks.
- Basic Linux profiling.
- Documentation and performance analysis.

### Explicitly Out of Scope

The following features will not be implemented in the initial version:

- Full NASDAQ ITCH protocol support.
- Live exchange connectivity.
- Network (UDP/TCP) delivery of the simulated feed (planned as the first optional extension).
- Actual order submission or trading.
- Complete limit order book implementation.
- Multiple producers or consumers.
- MPMC lock-free queues.
- Cross-process shared-memory communication.
- Distributed processing.
- Production-grade fault tolerance.
- Real-time visualization dashboard.
- Hardware timestamping or exchange-to-client clock synchronization.

These may be considered future extensions.

## 9. Two-Week Development Schedule

Before Day 1, the scaffolding is put in place: repository layout, CMake and tests, CI, Docker image, feed simulator, slice tool, CLI runner, and reporting. Core components start as stubs.

| Period | Tasks |
|---|---|
| Day 0 | Download data; review scaffolding; run the simulator end to end with stub components |
| Days 1–2 | Research ITCH format; implement basic binary parser |
| Days 3–4 | Add supported message types, validation, and parser tests |
| Days 5–6 | Implement SPSC ring buffer and correctness tests |
| Day 7 | Integrate parser and consumer threads |
| Days 8–9 | Implement timestamp instrumentation and statistics |
| Days 10–11 | Implement benchmarks and comparison experiments; set up the Linux benchmark machine |
| Days 12–13 | Profile on Linux, investigate bottlenecks, and optimize |
| Day 14 | Documentation, graphs, cleanup, and final validation |

The schedule prioritizes a working end-to-end system before performance optimization.

If implementation takes longer than expected, reduce the number of supported message types and experiments rather than compromising correctness.

## 10. Definition of Done

The project is considered complete when the following deliverables are available:

- [x] Feed simulator replaying historical ITCH data paced by real timestamps, with speed-up and unpaced modes.
- [x] CI passing on Linux with GCC, Clang, and sanitizer builds.
- [x] Binary market data parser supporting selected ITCH message types.
- [x] Custom SPSC ring buffer with correct atomic synchronization.
- [x] Unit and stress tests for the ring buffer.
- [x] Producer-consumer pipeline processing historical market data.
- [x] Mutex-based queue implementation for comparison.
- [x] Per-stage latency instrumentation.
- [x] End-to-end latency measurements.
- [x] p50, p90, p99, p99.9, and maximum latency reporting.
- [x] Throughput and queue utilization statistics.
- [ ] Reproducible benchmark suite.
- [ ] At least three documented performance experiments.
- [ ] Linux profiling results from a bare-metal machine.
- [ ] README with architecture diagrams and performance analysis.

## 11. Expected Outcome

The final result should be a compact but technically substantive C++ systems project demonstrating the ability to design, implement, test, and benchmark a low-latency data processing pipeline.

The project should provide concrete examples of:
- Binary protocol implementation.
- C++ concurrency and atomic synchronization.
- Cache-aware data structure design.
- Memory allocation optimization.
- Latency instrumentation and tail latency analysis.
- Performance profiling and experimental reasoning.

The most important outcome is not achieving a particular throughput or latency number. It is understanding the performance characteristics of the system, identifying bottlenecks, and being able to explain the engineering decisions behind the implementation.

**Primary objective: Build a correct, measurable, and well-understood low-latency market data pipeline within two weeks.**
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

The initial implementation will use historical market data replay rather than a live exchange connection.

## 2. Goals

The primary goals are:

1. Implement a binary market data parser supporting a subset of the NASDAQ TotalView-ITCH protocol.
2. Implement a bounded, preallocated SPSC ring buffer using C++ atomics.
3. Build a producer-consumer pipeline connecting the parser and a monitoring component.
4. Instrument the pipeline to measure latency at individual stages and end-to-end.
5. Collect throughput, latency distribution, and queue utilization statistics.
<!-- 6. Benchmark the implementation under different configurations. -->
<!-- 7. Investigate performance bottlenecks using Linux profiling tools. -->
6. Document implementation decisions, correctness considerations, and experimental results.

The emphasis is on correctness, performance, and understanding the underlying systems concepts rather than protocol completeness or production readiness.

## 3. System Architecture

The system will consist of three primary components.

### 3.1 Market Data Parser (Producer)

Responsible for reading and decoding binary market data messages.

Responsibilities:
- Read binary market data from a historical data file.
- Parse supported message types.
- Validate message lengths and fields.
- Decode binary fields into structured C++ representations.
- Attach timestamps to decoded events.
- Assign sequence numbers to events.
- Publish decoded events to the SPSC ring buffer.

The initial implementation will support a limited subset of ITCH message types sufficient to demonstrate binary parsing and event processing.

### 3.2 SPSC Ring Buffer

A bounded, fixed-capacity circular buffer connecting the producer and consumer.

Implementation requirements:
- Fixed capacity, allocated during initialization.
- Single producer and single consumer.
- Atomic producer and consumer indices.
- Correct acquire/release memory ordering.
- Cache-line separation of frequently modified atomic indices.
- No dynamic memory allocations during normal queue operations.
- Explicit handling of full and empty conditions.
- Correct construction, destruction, and object lifetime management.

The ring buffer should be implemented independently of the market data parser.

A mutex-protected queue will also be implemented as a performance baseline.

### 3.3 Latency Monitoring Consumer

Responsible for consuming decoded events and measuring pipeline performance.

Responsibilities:
- Consume events from the ring buffer.
- Record consumption timestamps.
- Calculate per-event latency.
- Maintain latency statistics.
- Track throughput and queue utilization.
- Detect dropped events and queue-full conditions.
- Produce benchmark reports.

The monitoring component should avoid unnecessary allocations and expensive operations in its hot path.

## 4. Data Flow and Instrumentation

The initial architecture will use two threads within a single process.

The producer thread reads and parses market data, then publishes events to the ring buffer. The consumer thread retrieves events and records latency measurements.

Each event will contain sufficient metadata to measure its journey through the pipeline.

### Timestamp Instrumentation

The following timestamps will be recorded:

| Timestamp | Description |
|---|---|
| T0 | Input data becomes available to the parser |
| T1 | Parsing begins |
| T2 | Parsing completes |
| T3 | Event is published to the ring buffer |
| T4 | Event is consumed by the monitoring thread |

The following latency measurements will be calculated:

- **Parsing latency:** T2 - T1
- **Publishing latency:** T3 - T2
- **Queue latency:** T4 - T3
- **End-to-end pipeline latency:** T4 - T0

Use a monotonic clock such as `std::chrono::steady_clock`.

End-to-end latency should be measured directly for each event rather than estimated by adding individual stage percentiles.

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
- p99.99, if sufficient samples are available.
- Maximum latency.
- Standard deviation.

Particular emphasis will be placed on p99 and p99.9 latency.

The implementation should support collecting individual latency samples into preallocated storage and calculating exact empirical percentiles after the benchmark completes.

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

Where practical, external profiling will collect:

- CPU utilization.
- Context switches.
- CPU migrations.
- Cache references and cache misses.
- Branch instructions and branch mispredictions.
- Instructions per cycle.
- Page faults.

## 6. Benchmarking and Experiments

A major deliverable is a reproducible benchmark suite that investigates how implementation choices affect throughput and latency.

### Experiment 1: Mutex Queue vs. SPSC Ring Buffer

Compare the custom SPSC implementation against a mutex-protected queue.

Measure:
- Throughput.
- Median latency.
- p99 latency.
- p99.9 latency.

### Experiment 2: False Sharing

Compare ring buffer implementations with and without cache-line separation of producer and consumer indices.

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

Compare publishing and consuming individual events against processing batches of events.

Investigate the tradeoff between throughput and individual-event latency.

### Experiment 6: CPU Affinity

Compare benchmark results with and without CPU affinity.

Investigate scheduling variability, CPU migrations, and latency consistency.

## 7. Technologies and Tools

**Language and build system**
- C++20
- CMake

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
- Unit tests
- Randomized tests where appropriate
- ThreadSanitizer
- AddressSanitizer
- UndefinedBehaviorSanitizer

## 8. Scope and Constraints

The initial implementation is intentionally limited to a two-week development period.

### Included in Scope

- Historical binary market data replay.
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

| Period | Tasks |
|---|---|
| Days 1–2 | Research ITCH format; implement basic binary parser |
| Days 3–4 | Add supported message types, validation, and parser tests |
| Days 5–6 | Implement SPSC ring buffer and correctness tests |
| Day 7 | Integrate parser and consumer threads |
| Days 8–9 | Implement timestamp instrumentation and statistics |
| Days 10–11 | Implement benchmarks and comparison experiments |
| Days 12–13 | Profile, investigate bottlenecks, and optimize |
| Day 14 | Documentation, graphs, cleanup, and final validation |

The schedule prioritizes a working end-to-end system before performance optimization.

If implementation takes longer than expected, reduce the number of supported message types and experiments rather than compromising correctness.

## 10. Definition of Done

The project is considered complete when the following deliverables are available:

- [ ] Binary market data parser supporting selected ITCH message types.
- [ ] Custom SPSC ring buffer with correct atomic synchronization.
- [ ] Unit and stress tests for the ring buffer.
- [ ] Producer-consumer pipeline processing historical market data.
- [ ] Mutex-based queue implementation for comparison.
- [ ] Per-stage latency instrumentation.
- [ ] End-to-end latency measurements.
- [ ] p50, p90, p99, p99.9, and maximum latency reporting.
- [ ] Throughput and queue utilization statistics.
- [ ] Reproducible benchmark suite.
- [ ] At least three documented performance experiments.
- [ ] Linux profiling results.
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
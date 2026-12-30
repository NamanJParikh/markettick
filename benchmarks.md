# Benchmark Results

Fill-in results for the experiments in [plan.md](plan.md) section 6. **Blank cells haven't been
measured yet.** Only numbers from the `bench` preset on bare-metal Linux belong here, not from macOS,
Docker, or WSL.

Latencies are in nanoseconds and, unless a table says otherwise, end-to-end (T4 - T0). Each cell is the
median of that statistic over 5 runs. Throughput comes from unpaced runs (`--speed max`) and latency from
paced runs (`--speed 1`), because an unpaced run can keep the queue full and mostly measure waiting.

## Summary

Write this last: two or three sentences with the headline numbers and what explains them.

>

## Test setup

| | |
|---|---|
| Date | |
| Commit | |
| CPU | AMD Ryzen 7 7800X3D (8 cores / 16 threads, 96 MB shared L3) |
| RAM | |
| OS and kernel | |
| Compiler and version | |
| Frequency governor / boost | |
| Producer CPU / consumer CPU | |
| Core isolation (`isolcpus`), if any | |
| Input file and replay window | |
| Events per run | |

## How to run

Paste this into a bash shell at the repo root. `run LABEL [options]` repeats a run 5 times and appends
to `results/bench.csv`; the commands under each experiment use it. Check the CPU numbers with
`lscpu -e` first: 2 and 3 should be different physical cores.

```sh
cmake --preset bench && cmake --build --preset bench
cp data/open5m.itch /dev/shm/        # made with itch-tool slice, see README.md
PIN="--producer-cpu 2 --consumer-cpu 3"
run() {
  local label="$1"; shift
  for _ in 1 2 3 4 5; do
    build/bench/markettick /dev/shm/open5m.itch --max-gap 1000 \
      --label "$label" --csv results/bench.csv "$@"
  done
}
```

A paced run of a 5-minute slice takes a little over 5 minutes, so 5 repeats take about half an hour per
label. To print the medians for every label (needs pandas, see README.md):

```sh
python3 -c 'import pandas as pd; print(pd.read_csv("results/bench.csv").groupby("label", sort=False).median(numeric_only=True).T.to_string(float_format="%.1f"))'
```

If you redo an experiment, delete its old rows from `results/bench.csv` first, or they count towards
the median.

## Baseline: latency by stage

SPSC queue, capacity 4096, paced. Uses the `spsc-1x` runs from experiment 1.

| Stage | min | p50 | p90 | p99 | p99.9 | p99.99 | max | mean | stddev |
|---|---|---|---|---|---|---|---|---|---|
| Parse (T2 - T1) | | | | | | | | | |
| Publish (T3 - T2) | | | | | | | | | |
| Queue (T4 - T3) | | | | | | | | | |
| End-to-end (T4 - T0) | | | | | | | | | |

Mean pacing lag (ns):

**What I learned:**

## Experiment 1: mutex queue vs. SPSC ring buffer

```sh
for q in spsc mutex; do
  run $q-max --queue $q --speed max $PIN
  run $q-1x  --queue $q --speed 1   $PIN
done
```

| Queue | Events/s | MB/s | p50 | p99 | p99.9 | max |
|---|---|---|---|---|---|---|
| SPSC | | | | | | |
| Mutex | | | | | | |

**What I learned:**

## Experiment 2: false sharing

`spsc` keeps the two indices on separate cache lines; `spsc-shared` doesn't. The `spsc` numbers are the
ones from experiment 1.

```sh
run shared-max --queue spsc-shared --speed max $PIN
run shared-1x  --queue spsc-shared --speed 1   $PIN
```

| Indices | Events/s | p50 | p99 | p99.9 | max |
|---|---|---|---|---|---|
| Separate cache lines (`spsc`) | | | | | |
| Unpadded (`spsc-shared`) | | | | | |

**What I learned:**

## Experiment 3: ring buffer capacity

```sh
for c in 64 1024 4096 65536 1048576; do
  run cap$c-max --capacity $c --speed max $PIN
  run cap$c-1x  --capacity $c --speed 1   $PIN
done
```

Buffer size assumes the current 96-byte `Event`. "Found full" counts events whose first push failed.

| Capacity | Buffer size | Events/s | Avg occupancy (unpaced) | Max occupancy (unpaced) | Found full (unpaced) | p50 | p99 | p99.9 |
|---|---|---|---|---|---|---|---|---|
| 64 | 6 KiB | | | | | | | |
| 1,024 | 96 KiB | | | | | | | |
| 4,096 | 384 KiB | | | | | | | |
| 65,536 | 6 MiB | | | | | | | |
| 1,048,576 | 96 MiB | | | | | | | |

**What I learned:**

## Experiment 4: producer-consumer imbalance

Raises the replay speed until the queue saturates. `spin` makes the producer wait when the queue is full;
`drop` discards the event. Adjust the speeds once you see where saturation starts. Latency here is from
the run at the listed speed, including `max`.

```sh
for s in 1 10 100 1000 max; do
  run speed$s-spin --speed $s --on-full spin $PIN
  run speed$s-drop --speed $s --on-full drop $PIN
done
```

| Speed | On full | Events/s | Avg occupancy | Max occupancy | Found full | Dropped | p50 | p99 | p99.9 |
|---|---|---|---|---|---|---|---|---|---|
| 1 | spin | | | | | | | | |
| 1 | drop | | | | | | | | |
| 10 | spin | | | | | | | | |
| 10 | drop | | | | | | | | |
| 100 | spin | | | | | | | | |
| 100 | drop | | | | | | | | |
| 1000 | spin | | | | | | | | |
| 1000 | drop | | | | | | | | |
| max | spin | | | | | | | | |
| max | drop | | | | | | | | |

If the consumer keeps up even at `max`, the queue never fills and these rows show no saturation.
`--consumer-work` adds busy work per event on the consumer to force it. Adjust the values around the point
where "found full" starts to climb.

```sh
for w in 100 300 1000; do
  run work$w-spin --speed max --consumer-work $w --on-full spin $PIN
  run work$w-drop --speed max --consumer-work $w --on-full drop $PIN
done
```

| Consumer work (ns) | On full | Events/s | Avg occupancy | Max occupancy | Found full | Dropped | p50 | p99 | p99.9 |
|---|---|---|---|---|---|---|---|---|---|
| 100 | spin | | | | | | | | |
| 100 | drop | | | | | | | | |
| 300 | spin | | | | | | | | |
| 300 | drop | | | | | | | | |
| 1000 | spin | | | | | | | | |
| 1000 | drop | | | | | | | | |

**What I learned:**

## Experiment 5: batch processing

Needs batched push and pop, which the queues and CLI don't have yet, so there is no command here.

| Batch size | Events/s | p50 | p99 | p99.9 |
|---|---|---|---|---|
| 1 (current) | | | | |
| 8 | | | | |
| 32 | | | | |
| 128 | | | | |

**What I learned:**

## Experiment 6: CPU affinity

The same-core row is an optional extra. CPUs 2 and 10 are normally two hardware threads of one core on
this chip, so they share L1 and L2 but compete for execution resources. Confirm with `lscpu -e`.

```sh
run nopin-max --speed max
run nopin-1x  --speed 1
run cores-max --speed max --producer-cpu 2 --consumer-cpu 3
run cores-1x  --speed 1   --producer-cpu 2 --consumer-cpu 3
run smt-max   --speed max --producer-cpu 2 --consumer-cpu 10
run smt-1x    --speed 1   --producer-cpu 2 --consumer-cpu 10
```

| Placement | Events/s | p50 | p99 | p99.9 | max | stddev |
|---|---|---|---|---|---|---|
| Not pinned | | | | | | |
| Separate cores (2, 3) | | | | | | |
| Same core (2, 10), optional | | | | | | |

**What I learned:**

## Hardware counters

One unpaced run per queue. The counters cover the whole process, including the scan and prefault before
the replay starts, so use them to compare queues rather than as per-event costs.

```sh
for q in spsc spsc-shared mutex; do
  scripts/perf_stat.sh $q -- /dev/shm/open5m.itch --max-gap 1000 --queue $q --speed max $PIN
done
```

| Counter | SPSC | SPSC unpadded | Mutex |
|---|---|---|---|
| Instructions per cycle | | | |
| Cache misses / references (%) | | | |
| L1d load misses / loads (%) | | | |
| Branch misses / branches (%) | | | |
| Context switches | | | |
| CPU migrations | | | |
| Page faults | | | |

**What I learned:**

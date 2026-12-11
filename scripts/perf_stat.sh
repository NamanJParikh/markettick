#!/usr/bin/env bash
# Run markettick under `perf stat` (plan.md section 5.4). Linux only, ideally bare metal: VMs and
# Docker on macOS usually can't read hardware counters.
#
#   scripts/perf_stat.sh LABEL -- [markettick args...]
#   scripts/perf_stat.sh spsc -- data/open5m.itch --speed max --producer-cpu 2 --consumer-cpu 3
#
# Writes results/perf/LABEL.txt (human-readable) and passes --label LABEL to markettick.
# If perf reports "not supported" counters, try: sudo sysctl kernel.perf_event_paranoid=1
set -euo pipefail

if [ $# -lt 2 ] || [ "$2" != "--" ]; then
    sed -n '2,10p' "$0"; exit 2
fi
label="$1"; shift 2

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
bin="${MARKETTICK_BIN:-$repo_root/build/bench/markettick}"
out_dir="$repo_root/results/perf"
mkdir -p "$out_dir"

if ! command -v perf >/dev/null; then
    echo "perf not found (Ubuntu: sudo apt install linux-tools-common linux-tools-\$(uname -r))" >&2
    exit 1
fi
[ -x "$bin" ] || { echo "$bin not built: cmake --preset bench && cmake --build --preset bench" >&2; exit 1; }

events="task-clock,context-switches,cpu-migrations,page-faults,cycles,instructions,\
branches,branch-misses,cache-references,cache-misses,L1-dcache-loads,L1-dcache-load-misses"

perf stat -e "$events" -o "$out_dir/$label.txt" -- "$bin" "$@" --label "$label"
echo "perf counters: $out_dir/$label.txt"
cat "$out_dir/$label.txt"

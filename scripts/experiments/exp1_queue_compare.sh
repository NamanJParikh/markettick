#!/usr/bin/env bash
# Experiment 1 (plan.md section 6): SPSC ring buffer vs mutex queue.
# A template for the other experiments: same input, one variable changed, results labelled.
#
#   scripts/experiments/exp1_queue_compare.sh data/open5m.itch [extra markettick args...]
#
# Runs each queue twice: unpaced (throughput) and paced at 1x (latency), pinning threads when
# PRODUCER_CPU / CONSUMER_CPU are set. Writes CSVs and plots to results/exp1/.
set -euo pipefail

if [ $# -lt 1 ]; then sed -n '2,9p' "$0"; exit 2; fi
input="$1"; shift

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
bin="${MARKETTICK_BIN:-$repo_root/build/bench/markettick}"
out="$repo_root/results/exp1"
mkdir -p "$out"
rm -f "$out/summary.csv"

pin=()
[ -n "${PRODUCER_CPU:-}" ] && pin+=(--producer-cpu "$PRODUCER_CPU")
[ -n "${CONSUMER_CPU:-}" ] && pin+=(--consumer-cpu "$CONSUMER_CPU")

for queue in spsc mutex; do
    for speed in max 1; do
        label="$queue-speed$speed"
        echo ">>> $label"
        "$bin" "$input" --queue "$queue" --speed "$speed" --label "$label" \
            --csv "$out/summary.csv" --samples "$out/samples-$label.csv" ${pin[@]+"${pin[@]}"} "$@"
    done
done

plot="$repo_root/scripts/plot_latency.py"
python3 "$plot" compare "$out/summary.csv" -o "$out/compare.png"
python3 "$plot" pctl "$out"/samples-*-speed1.csv -o "$out/percentiles-paced.png"
python3 "$plot" hist "$out"/samples-*-speed1.csv -o "$out/histogram-paced.png"
echo "results in $out"

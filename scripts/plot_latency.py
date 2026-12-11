#!/usr/bin/env python3
"""Plots for markettick results.

  plot_latency.py hist    SAMPLES.csv [SAMPLES.csv ...] [--stage end_to_end] -o hist.png
  plot_latency.py pctl    SAMPLES.csv [SAMPLES.csv ...] [--stage end_to_end] -o pctl.png
  plot_latency.py compare SUMMARY.csv [--stage end_to_end] [--metrics p50,p99,p999] -o cmp.png

SAMPLES.csv comes from `markettick --samples`, SUMMARY.csv from `markettick --csv`.
Each run is identified by its --label, so give every variant of an experiment a distinct label.

  hist     latency histogram on a log x-axis, one series per label
  pctl     latency by percentile (x-axis spaced so 90 / 99 / 99.9 / 99.99 are equal steps),
           the usual way to show tail latency
  compare  grouped bars of chosen percentiles per label, from the summary CSV

Requires pandas and matplotlib (`pip install pandas matplotlib`).
"""

import argparse
import sys

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
import pandas as pd  # noqa: E402

PERCENTILE_LABELS = {"p50": "p50", "p90": "p90", "p99": "p99", "p999": "p99.9", "p9999": "p99.99", "max": "max"}


def load_samples(paths, stage):
    frames = [pd.read_csv(p) for p in paths]
    df = pd.concat(frames, ignore_index=True)
    df = df[df["stage"] == stage]
    if df.empty:
        sys.exit(f"no samples for stage '{stage}' in {', '.join(paths)}")
    df["label"] = df["label"].fillna("(unlabelled)").astype(str)
    return df


def cmd_hist(args):
    df = load_samples(args.files, args.stage)
    lo = max(df["latency_ns"].min(), 1)
    hi = df["latency_ns"].max()
    bins = np.logspace(np.log10(lo), np.log10(hi + 1), 80)

    fig, ax = plt.subplots(figsize=(9, 5))
    for label, g in df.groupby("label"):
        ax.hist(g["latency_ns"].clip(lower=1), bins=bins, histtype="step", linewidth=1.5, label=label)
    ax.set_xscale("log")
    ax.set_yscale("log")
    ax.set_xlabel("latency (ns)")
    ax.set_ylabel("events")
    ax.set_title(f"{args.stage} latency distribution")
    ax.legend()
    ax.grid(True, which="both", alpha=0.3)
    fig.tight_layout()
    fig.savefig(args.output, dpi=150)


def cmd_pctl(args):
    df = load_samples(args.files, args.stage)
    # x = -log10(1 - p): p50 -> 0.3, p90 -> 1, p99 -> 2, p99.9 -> 3, p99.99 -> 4
    fig, ax = plt.subplots(figsize=(9, 5))
    for label, g in df.groupby("label"):
        v = np.sort(g["latency_ns"].to_numpy())
        n = len(v)
        p = (np.arange(1, n + 1) - 0.5) / n
        ax.plot(-np.log10(1 - p), v, linewidth=1.5, label=f"{label} (n={n:,})")
    ticks = [0.5, 0.9, 0.99, 0.999, 0.9999, 0.99999]
    ax.set_xticks([-np.log10(1 - t) for t in ticks])
    ax.set_xticklabels([f"{t * 100:g}%" for t in ticks])
    ax.set_xlim(left=0)
    ax.set_yscale("log")
    ax.set_xlabel("percentile")
    ax.set_ylabel("latency (ns)")
    ax.set_title(f"{args.stage} latency by percentile")
    ax.legend()
    ax.grid(True, which="both", alpha=0.3)
    fig.tight_layout()
    fig.savefig(args.output, dpi=150)


def cmd_compare(args):
    df = pd.read_csv(args.file)
    df["label"] = df["label"].fillna("(unlabelled)").astype(str)
    # If a label was run several times, use its latest row.
    df = df.groupby("label", sort=False).tail(1)
    metrics = args.metrics.split(",")
    cols = [f"{args.stage}_{m}" for m in metrics]
    missing = [c for c in cols if c not in df.columns]
    if missing:
        sys.exit(f"columns not in {args.file}: {', '.join(missing)}")

    x = np.arange(len(df))
    width = 0.8 / len(cols)
    fig, ax = plt.subplots(figsize=(max(6, 1.6 * len(df) + 3), 5))
    for i, (m, c) in enumerate(zip(metrics, cols)):
        bars = ax.bar(x + i * width - 0.4 + width / 2, df[c], width, label=PERCENTILE_LABELS.get(m, m))
        ax.bar_label(bars, fmt="%.0f", fontsize=8, padding=2)
    ax.set_xticks(x)
    ax.set_xticklabels(df["label"], rotation=20, ha="right")
    ax.set_ylabel("latency (ns)")
    ax.set_yscale("log")
    ax.set_title(f"{args.stage} latency by run")
    ax.legend()
    ax.grid(True, axis="y", which="both", alpha=0.3)
    fig.tight_layout()
    fig.savefig(args.output, dpi=150)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    stages = ["parse", "publish", "queue", "end_to_end"]

    for name, fn in (("hist", cmd_hist), ("pctl", cmd_pctl)):
        p = sub.add_parser(name)
        p.add_argument("files", nargs="+")
        p.add_argument("--stage", default="end_to_end", choices=stages)
        p.add_argument("-o", "--output", required=True)
        p.set_defaults(fn=fn)

    p = sub.add_parser("compare")
    p.add_argument("file")
    p.add_argument("--stage", default="end_to_end", choices=stages)
    p.add_argument("--metrics", default="p50,p99,p999")
    p.add_argument("-o", "--output", required=True)
    p.set_defaults(fn=cmd_compare)

    args = ap.parse_args()
    args.fn(args)
    print(f"wrote {args.output}")


if __name__ == "__main__":
    main()

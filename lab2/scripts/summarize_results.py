#!/usr/bin/env python3
import csv
import statistics
import sys
from collections import defaultdict


def main() -> int:
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} results.csv", file=sys.stderr)
        return 1

    rows = []
    with open(sys.argv[1], newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            row["processes"] = int(row["processes"])
            row["time_sec"] = float(row["time_sec"])
            rows.append(row)

    if not rows:
        print("No measurements found", file=sys.stderr)
        return 1

    grouped = defaultdict(list)
    for row in rows:
        grouped[row["processes"]].append(row["time_sec"])

    baseline_p = min(grouped)
    baseline = statistics.mean(grouped[baseline_p])

    print("\nSummary")
    print("processes,mean_time_sec,min_time_sec,speedup,efficiency")
    for p in sorted(grouped):
        times = grouped[p]
        mean_time = statistics.mean(times)
        min_time = min(times)
        speedup = baseline / mean_time
        efficiency = speedup / (p / baseline_p)
        print(f"{p},{mean_time:.6f},{min_time:.6f},{speedup:.3f},{efficiency:.3f}")

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

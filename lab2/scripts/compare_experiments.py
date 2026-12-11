#!/usr/bin/env python3
import csv
import statistics
import sys
from collections import defaultdict
from pathlib import Path


def read_summary(path: Path):
    rows = []
    with path.open(newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            row["vertices"] = int(row["vertices"])
            row["processes"] = int(row["processes"])
            row["time_sec"] = float(row["time_sec"])
            rows.append(row)

    grouped = defaultdict(list)
    for row in rows:
        grouped[row["processes"]].append(row["time_sec"])

    baseline_p = min(grouped)
    baseline = statistics.mean(grouped[baseline_p])
    vertices = rows[0]["vertices"] if rows else 0

    summary = []
    for p in sorted(grouped):
        times = grouped[p]
        mean_time = statistics.mean(times)
        min_time = min(times)
        speedup = baseline / mean_time
        efficiency = speedup / (p / baseline_p)
        summary.append(
            {
                "vertices": vertices,
                "processes": p,
                "mean_time_sec": mean_time,
                "min_time_sec": min_time,
                "speedup": speedup,
                "efficiency": efficiency,
            }
        )
    return summary


def main() -> int:
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} result1.csv [result2.csv ...]", file=sys.stderr)
        return 1

    summaries = []
    for arg in sys.argv[1:]:
        summaries.extend(read_summary(Path(arg)))

    print("vertices,processes,mean_time_sec,min_time_sec,speedup,efficiency")
    for row in summaries:
        print(
            f"{row['vertices']},{row['processes']},"
            f"{row['mean_time_sec']:.6f},{row['min_time_sec']:.6f},"
            f"{row['speedup']:.3f},{row['efficiency']:.3f}"
        )

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

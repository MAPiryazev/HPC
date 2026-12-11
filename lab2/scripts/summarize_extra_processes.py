#!/usr/bin/env python3
"""Summarize repeated MPI measurements separately for each graph size."""
import argparse
import csv
import statistics
import sys
from collections import defaultdict
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('measurements', type=Path)
    args = parser.parse_args()
    grouped = defaultdict(list)
    checksums = defaultdict(set)
    parameters = defaultdict(set)
    with args.measurements.open(newline='', encoding='utf-8') as f:
        for row in csv.DictReader(f):
            n, p, time = int(row['vertices']), int(row['processes']), float(row['time_sec'])
            if time <= 0:
                raise ValueError('All measured times must be positive')
            grouped[(n, p)].append(time)
            checksums[n].add(row['checksum'])
            parameters[n].add((row['density'], row['max_weight'], row['source'], row['seed']))
    if not grouped:
        raise ValueError('No measurements found')
    if any(len(v) != 1 for v in checksums.values()) or any(len(v) != 1 for v in parameters.values()):
        raise ValueError('Inconsistent checksums or graph parameters')

    writer = csv.writer(sys.stdout, lineterminator='\n')
    writer.writerow(['vertices', 'processes', 'repeats', 'mean_time_sec', 'median_time_sec',
                     'min_time_sec', 'max_time_sec', 'speedup', 'efficiency'])
    for n, p in sorted(grouped):
        if (n, 1) not in grouped:
            raise ValueError(f'No one-process baseline for n={n}')
        times = grouped[(n, p)]
        mean = statistics.mean(times)
        speedup = statistics.mean(grouped[(n, 1)]) / mean
        writer.writerow([n, p, len(times), f'{mean:.6f}', f'{statistics.median(times):.6f}',
                         f'{min(times):.6f}', f'{max(times):.6f}', f'{speedup:.3f}', f'{speedup / p:.3f}'])


if __name__ == '__main__':
    main()

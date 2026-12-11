#!/usr/bin/env python3
"""Independent correctness and compatibility checks for the C++ MPI program."""
import csv
import subprocess
import sys

PROGRAM = "./dijkstra_mpi_cpp"
INF = (2**31 - 1) // 4
MASK32 = 2**32 - 1
MASK63 = 2**63 - 1


def mix32(x):
    x &= MASK32
    x ^= x >> 16
    x = (x * 0x7FEB352D) & MASK32
    x ^= x >> 15
    x = (x * 0x846CA68B) & MASK32
    x ^= x >> 16
    return x


def edge_hash(seed, i, j):
    return mix32((seed & MASK32) ^ ((i * 0x9E3779B9) & MASK32) ^ ((j * 0x85EBCA6B) & MASK32))


def independent_distances(n, density, max_weight, seed, source):
    # A separate Floyd-Warshall implementation checks the MPI Dijkstra result.
    graph = [[0 if i == j else INF for j in range(n)] for i in range(n)]
    threshold = int(density * 4294967295.0)
    for i in range(n):
        for j in range(i + 1, n):
            if j == i + 1 or edge_hash(seed, i, j) <= threshold:
                w = edge_hash((seed + 17) & MASK32, i, j) % max_weight + 1
                graph[i][j] = graph[j][i] = w
    for k in range(n):
        for i in range(n):
            for j in range(n):
                graph[i][j] = min(graph[i][j], graph[i][k] + graph[k][j])
    return graph[source]


def checksum(distances):
    result = 0
    for value in distances:
        result = (result * 1315423911 + value) & MASK63
    return result


def run(p, *args, expected_return=0):
    command = ["mpirun", "--oversubscribe", "-np", str(p), PROGRAM, *args]
    result = subprocess.run(command, text=True, capture_output=True, timeout=30)
    if (result.returncode == 0) != (expected_return == 0):
        raise AssertionError(f"unexpected status {result.returncode}: {' '.join(command)}\n{result.stdout}\n{result.stderr}")
    return result


def main():
    cases = [
        (1, 0.0, 10, 1, 0, [1, 2, 4]),
        (3, 0.0, 10, 4, 2, [1, 2, 4]),
        (10, 1.0, 10, 17, 5, [1, 3, 4]),
        (11, 0.25, 100, 42, 8, [1, 2, 4]),
    ]
    for n, density, weight, seed, source, counts in cases:
        expected = checksum(independent_distances(n, density, weight, seed, source))
        for p in counts:
            result = run(p, "-n", str(n), "-d", str(density), "-w", str(weight),
                         "--seed", str(seed), "-s", str(source), "--verify")
            row = next(csv.DictReader(result.stdout.splitlines()))
            if row["verified"] != "yes" or int(row["checksum"]) != expected:
                raise AssertionError(f"incorrect result: {row}, expected checksum {expected}")
            print(f"OK n={n} p={p} source={source} checksum={expected}")

    for args in [("-n", "0"), ("-n", "3", "-s", "3"), ("-d", "nan"),
                 ("-d", "inf"), ("-w", str(INF)), ("-n", "100", "-w", str(INF - 1)),
                 ("--seed", "invalid"), ("--vertices",)]:
        run(2, *args, expected_return=1)
        print(f"OK rejected {' '.join(args)}")
    run(1, "--help")
    print("All independent MPI checks passed.")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except (AssertionError, subprocess.TimeoutExpired) as error:
        print(error, file=sys.stderr)
        raise SystemExit(1)

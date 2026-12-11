#!/usr/bin/env python3
"""Run reproducible sequential/MPI comparisons without touching old results."""

import argparse
import csv
from datetime import datetime
import json
import math
import os
from pathlib import Path
import platform
import re
import shlex
import statistics
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
NUMBER = r"[-+]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][-+]?\d+)?"


def parse_result(output, size, processes, epsilon, max_iterations):
    def field(pattern, convert):
        matches = re.findall(pattern, output, flags=re.MULTILINE)
        if len(matches) != 1:
            raise ValueError(f"expected exactly one result for {pattern!r}, got {len(matches)}")
        return convert(matches[0])

    grid = re.findall(r"^Grid size:\s*(\d+)\s*x\s*(\d+)\s*$", output, re.MULTILINE)
    if len(grid) != 1 or tuple(map(int, grid[0])) != (size, size):
        raise ValueError(f"unexpected grid size: {grid}")
    iterations = field(r"^Iterations:\s*(\d+)\s*$", int)
    difference = field(rf"^Final difference:\s*({NUMBER})\s*$", float)
    elapsed = field(rf"^Execution time:\s*({NUMBER})\s*seconds\s*$", float)
    if processes is not None:
        actual = field(r"^Processes:\s*(\d+)\s*$", int)
        if actual != processes:
            raise ValueError(f"expected {processes} processes, got {actual}")
    if not 0 < iterations <= max_iterations:
        raise ValueError(f"invalid iteration count: {iterations}")
    converged = field(r"^Converged:\s*(yes|no)\s*$", str)
    if converged != "yes" or not math.isfinite(difference) or not 0 <= difference < epsilon:
        raise ValueError(f"did not converge: difference={difference}, epsilon={epsilon}")
    if not math.isfinite(elapsed) or elapsed <= 0:
        raise ValueError(f"invalid time: {elapsed}")
    return {"iterations": iterations, "difference": difference, "time": elapsed}


def version(command):
    try:
        result = subprocess.run(command, cwd=ROOT, text=True, stdout=subprocess.PIPE,
                                stderr=subprocess.STDOUT, timeout=10, check=False)
        return result.stdout.strip()[:4000] or f"exit {result.returncode}"
    except (OSError, subprocess.SubprocessError) as exc:
        return f"unavailable: {exc}"


def execute(command, log, size, processes, epsilon, max_iterations):
    # Persist command and full output even if the command fails or is interrupted.
    with log.open("x", encoding="utf-8") as stream:
        stream.write("$ " + shlex.join(command) + "\n")
        stream.flush()
        try:
            result = subprocess.run(command, cwd=ROOT, stdout=stream,
                                    stderr=subprocess.STDOUT, check=False)
        except OSError as exc:
            stream.write(f"\nLaunch error: {exc}\n")
            raise RuntimeError(f"could not launch {command[0]} (see {log})") from exc
    if result.returncode:
        raise RuntimeError(f"command exited {result.returncode} (see {log})")
    try:
        return parse_result(log.read_text(encoding="utf-8", errors="replace"),
                            size, processes, epsilon, max_iterations)
    except ValueError as exc:
        raise RuntimeError(f"invalid result in {log}: {exc}") from exc


def plot_results(rows, sizes, processes, output):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    styles = [("#257de0", "o", "-"), ("#f47230", "s", "--")]
    metrics = [("time", "Execution time (seconds)", "MPI execution time", "execution_time.png"),
               ("speedup", "Speedup vs. sequential", "Parallel speedup", "speedup.png"),
               ("efficiency", "Efficiency (%)", "Parallel efficiency", "efficiency.png")]
    for metric, ylabel, title, filename in metrics:
        fig, ax = plt.subplots(figsize=(9, 5.3))
        for index, size in enumerate(sizes):
            color, marker, line = styles[index]
            series = [row for row in rows if row["size"] == size]
            ax.plot(processes, [row[metric] for row in series], color=color,
                    marker=marker, linestyle=line, linewidth=2, markersize=8,
                    label=f"{size} × {size}")
        ax.set(xlabel="Number of MPI processes", ylabel=ylabel, title=title)
        ax.set_xticks(processes)
        ax.set_ylim(bottom=0)
        ax.grid(axis="y", color="#dddddd", linewidth=0.7)
        ax.set_axisbelow(True)
        ax.legend(title="Grid size", frameon=False)
        for index, size in enumerate(sizes):
            series = [row for row in rows if row["size"] == size]
            ax.annotate(f"{size} × {size}", (processes[-1], series[-1][metric]),
                        xytext=(6, 8 + index * 12), textcoords="offset points",
                        fontsize=9, color="#191919")
        ax.margins(x=0.18, y=0.15)
        ax.spines["top"].set_visible(False)
        ax.spines["right"].set_visible(False)
        fig.tight_layout()
        fig.savefig(output / filename, dpi=200)
        plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sizes", type=int, nargs=2, required=True)
    parser.add_argument("--processes", type=int, nargs="+", required=True)
    parser.add_argument("--repeats", type=int, default=5)
    parser.add_argument("--epsilon", type=float, default=1e-5)
    parser.add_argument("--max-iterations", type=int, default=1_000_000)
    parser.add_argument("--launcher", default="mpirun")
    parser.add_argument("--mpi-flags", default="")
    parser.add_argument("--output", type=Path, default=ROOT / "results/comparisons")
    parser.add_argument("--bin-dir", type=Path, default=ROOT / ".compare-bin")
    parser.add_argument("--compiler", default="g++")
    parser.add_argument("--mpi-compiler", default="mpic++")
    parser.add_argument("--compiler-flags", default="")
    args = parser.parse_args()
    if (min(args.sizes) < 3 or args.sizes[0] == args.sizes[1]
            or any(p < 1 or p > min(args.sizes) - 2 for p in args.processes)
            or len(set(args.processes)) != len(args.processes) or args.repeats < 1
            or not math.isfinite(args.epsilon) or args.epsilon <= 0
            or args.max_iterations < 1):
        parser.error("invalid sizes, process counts, repeats, epsilon or iteration limit")
    args.processes.sort()
    if not args.bin_dir.is_absolute():
        args.bin_dir = ROOT / args.bin_dir
    if not args.output.is_absolute():
        args.output = ROOT / args.output
    launcher = shlex.split(args.launcher)
    flags = shlex.split(args.mpi_flags)
    if not launcher:
        parser.error("launcher must not be empty")
    # Fail before a potentially long benchmark if plotting dependencies are missing.
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot  # Check plotting dependencies before measuring.
    except ImportError:
        parser.error("Matplotlib is required; install it before running the experiment")

    args.output.mkdir(parents=True, exist_ok=True)
    # mkdir without exist_ok means results are never accidentally overwritten.
    run = args.output / datetime.now().strftime("%Y%m%d-%H%M%S-%f")
    run.mkdir()
    print(f"Results directory: {run.resolve()}", flush=True)
    metadata = {
        "sizes": args.sizes, "processes": args.processes, "repeats": args.repeats,
        "epsilon": args.epsilon, "max_iterations": args.max_iterations,
        "mpi_launcher": launcher, "mpi_flags": flags, "platform": platform.platform(),
        "processor": platform.processor(), "logical_cpus": os.cpu_count(),
        "python": sys.version, "matplotlib": matplotlib.__version__,
        "compiler_command": args.compiler, "mpi_compiler_command": args.mpi_compiler,
        "compiler_flags": args.compiler_flags,
        "compiler": version(shlex.split(args.compiler) + ["--version"]),
        "mpi_compiler": version(shlex.split(args.mpi_compiler) + ["--version"]),
        "mpi_launcher_version": version(launcher + ["--version"]),
        "git_revision": version(["git", "rev-parse", "HEAD"]),
        "git_status": version(["git", "status", "--short", "--", "."]),
    }
    (run / "metadata.json").write_text(json.dumps(metadata, indent=2, ensure_ascii=False) + "\n")
    rows = []
    total = len(args.sizes) * args.repeats * (1 + len(args.processes))
    progress = 0
    for size in args.sizes:
        size_dir = run / str(size)
        size_dir.mkdir()
        arguments = [str(size), str(args.epsilon), str(args.max_iterations), "0"]
        sequential = []
        expected_iterations = None
        expected_difference = None
        for processes in [None] + args.processes:
            samples = []
            for repeat in range(1, args.repeats + 1):
                progress += 1
                label = "sequential" if processes is None else f"mpi-{processes}"
                print(f"[{progress}/{total}] {size}x{size} {label}, run {repeat}/{args.repeats}", flush=True)
                command = ([str(args.bin_dir / "sequential")] if processes is None else
                           launcher + flags + ["-np", str(processes), str(args.bin_dir / "parallel")]) + arguments
                result = execute(command, size_dir / f"{label}-{repeat}.log", size,
                                 processes, args.epsilon, args.max_iterations)
                if expected_iterations is None:
                    expected_iterations = result["iterations"]
                    expected_difference = result["difference"]
                elif result["iterations"] != expected_iterations or not math.isclose(
                        result["difference"], expected_difference, rel_tol=1e-9, abs_tol=1e-14):
                    raise RuntimeError(f"inconsistent iterations or final difference for {size}x{size}: "
                                       f"got {result['iterations']} / {result['difference']}, "
                                       f"expected {expected_iterations} / {expected_difference}")
                samples.append(result["time"])
            if processes is None:
                sequential = samples
            else:
                seq_time = statistics.median(sequential)
                mpi_time = statistics.median(samples)
                speedup = seq_time / mpi_time
                rows.append({"size": size, "processes": processes, "sequential_time": seq_time,
                             "time": mpi_time, "speedup": speedup,
                             "efficiency": 100 * speedup / processes,
                             "iterations": expected_iterations})
    with (run / "summary.csv").open("x", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    plot_results(rows, args.sizes, args.processes, run)
    print(f"Complete: {run.resolve()}")


if __name__ == "__main__":
    try:
        main()
    except (RuntimeError, OSError, ValueError) as exc:
        print(f"Error: {exc}", file=sys.stderr)
        sys.exit(1)


import re
import csv
import statistics
from pathlib import Path

import numpy as np
import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parent.parent
RESULTS = ROOT / "results"
PLOTS = RESULTS / "plots"

PLOTS.mkdir(parents=True, exist_ok=True)


def read_times(filename):
    text = filename.read_text()
    return [
        float(value)
        for value in re.findall(
            r"Execution time:\s*([\d.]+)\s*seconds", text
        )
    ]


def read_mpi_results(filename):
    text = filename.read_text().splitlines()
    results = {}
    current_processes = None

    for line in text:
        process_match = re.search(r"Processes:\s*(\d+)", line)
        time_match = re.search(
            r"Execution time:\s*([\d.]+)\s*seconds", line
        )

        if process_match:
            current_processes = int(process_match.group(1))

        if time_match and current_processes is not None:
            results.setdefault(current_processes, []).append(
                float(time_match.group(1))
            )

    return results


# Чтение результатов экспериментов
seq_times = read_times(RESULTS / "benchmarks/sequential.txt")
mpi_times = read_mpi_results(RESULTS / "benchmarks/mpi.txt")

if len(seq_times) != 5:
    raise ValueError(f"Expected 5 sequential runs, got {len(seq_times)}")

T_seq = statistics.median(seq_times)

processes = sorted(mpi_times)
times = [statistics.median(mpi_times[p]) for p in processes]

speedups = [T_seq / t for t in times]
efficiencies = [s / p * 100 for s, p in zip(speedups, processes)]

# Вывод итоговой таблицы
print(f"Sequential median: {T_seq:.6f} seconds\n")
print(f"{'Processes':>10} {'Time':>12} {'Speedup':>12} {'Efficiency':>12}")

for p, t, s, e in zip(processes, times, speedups, efficiencies):
    print(f"{p:>10} {t:>12.6f} {s:>11.3f}x {e:>11.2f}%")

# Сохранение таблицы
with open(RESULTS / "benchmarks/summary.csv", "w", newline="") as f:
    writer = csv.writer(f)
    writer.writerow(["Processes", "Time (s)", "Speedup", "Efficiency (%)"])

    for row in zip(processes, times, speedups, efficiencies):
        writer.writerow(row)


# График 1: время выполнения
plt.figure(figsize=(9, 5))
plt.axhline(T_seq, linestyle="--", label="Sequential")
plt.plot(processes, times, marker="o", label="MPI")
plt.xlabel("Number of processes")
plt.ylabel("Execution time (seconds)")
plt.title("Execution time")
plt.xticks(processes)
plt.grid(True)
plt.legend()
plt.tight_layout()
plt.savefig(PLOTS / "execution_time.png", dpi=200)
plt.close()


# График 2: ускорение
plt.figure(figsize=(9, 5))
plt.plot(processes, speedups, marker="o", label="Measured speedup")
plt.plot(processes, processes, linestyle="--", label="Linear speedup")
plt.xlabel("Number of processes")
plt.ylabel("Speedup")
plt.title("Parallel speedup")
plt.xticks(processes)
plt.grid(True)
plt.legend()
plt.tight_layout()
plt.savefig(PLOTS / "speedup.png", dpi=200)
plt.close()


# График 3: эффективность
plt.figure(figsize=(9, 5))
plt.plot(processes, efficiencies, marker="o")
plt.xlabel("Number of processes")
plt.ylabel("Efficiency (%)")
plt.title("Parallel efficiency")
plt.xticks(processes)
plt.grid(True)
plt.tight_layout()
plt.savefig(PLOTS / "efficiency.png", dpi=200)
plt.close()


# График 4: распределение температуры
temperature = np.loadtxt(
    RESULTS / "temperature_mpi.csv",
    delimiter=","
)

plt.figure(figsize=(8, 6))
image = plt.imshow(temperature, cmap="inferno", origin="upper")
plt.colorbar(image, label="Temperature (°C)")
plt.title("Stationary temperature distribution")
plt.xlabel("Grid column")
plt.ylabel("Grid row")
plt.tight_layout()
plt.savefig(PLOTS / "temperature_distribution.png", dpi=200)
plt.close()

print("\nPlots saved to:", PLOTS)
print("Summary saved to:", RESULTS / "benchmarks/summary.csv")

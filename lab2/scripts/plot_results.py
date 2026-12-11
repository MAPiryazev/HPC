#!/usr/bin/env python3
import argparse
import csv
import html
import sys
from collections import defaultdict
from pathlib import Path


COLORS = ["#257de0", "#f47230", "#00b894"]
LINE_STYLES = ["", "8 4", "2 3"]


def points(path: Path):
    by_n = defaultdict(list)
    with path.open(newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            by_n[int(row["vertices"])].append(
                {
                    "processes": int(row["processes"]),
                    "time": float(row["mean_time_sec"]),
                    "speedup": float(row["speedup"]),
                    "efficiency": float(row["efficiency"]),
                }
            )
    for values in by_n.values():
        values.sort(key=lambda x: x["processes"])
    return dict(sorted(by_n.items()))


def write_dat_files(data, out_dir: Path):
    out_dir.mkdir(parents=True, exist_ok=True)
    time_file = out_dir / "time.dat"
    speedup_file = out_dir / "speedup.dat"
    efficiency_file = out_dir / "efficiency.dat"

    with time_file.open("w") as tf, speedup_file.open("w") as sf, efficiency_file.open("w") as ef:
        tf.write("vertices processes mean_time_sec\n")
        sf.write("vertices processes speedup\n")
        ef.write("vertices processes efficiency\n")
        for n, rows in data.items():
            for row in rows:
                tf.write(f"{n} {row['processes']} {row['time']:.6f}\n")
                sf.write(f"{n} {row['processes']} {row['speedup']:.3f}\n")
                ef.write(f"{n} {row['processes']} {row['efficiency']:.3f}\n")
            tf.write("\n")
            sf.write("\n")
            ef.write("\n")


def nice_ticks(max_value, count=5):
    if max_value <= 0:
        return [0, 1]
    return [max_value * i / count for i in range(count + 1)]


def svg_chart(data, metric, title, y_label, out_path: Path):
    width = 920
    height = 560
    left = 86
    right = 190
    top = 54
    bottom = 78
    plot_w = width - left - right
    plot_h = height - top - bottom

    process_values = sorted({row["processes"] for rows in data.values() for row in rows})
    x_min = min(process_values)
    x_max = max(process_values)
    y_max = max(row[metric] for rows in data.values() for row in rows) * 1.12

    def x_pos(p):
        if x_max == x_min:
            return left + plot_w / 2
        return left + (p - x_min) / (x_max - x_min) * plot_w

    def y_pos(v):
        return top + plot_h - (v / y_max) * plot_h

    items = []
    items.append(f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}" viewBox="0 0 {width} {height}">')
    items.append('<rect width="100%" height="100%" fill="white"/>')
    items.append(f'<text x="{width / 2}" y="28" text-anchor="middle" font-family="Arial" font-size="22" font-weight="bold">{html.escape(title)}</text>')

    # Axes.
    items.append(f'<line x1="{left}" y1="{top}" x2="{left}" y2="{top + plot_h}" stroke="#222" stroke-width="1.5"/>')
    items.append(f'<line x1="{left}" y1="{top + plot_h}" x2="{left + plot_w}" y2="{top + plot_h}" stroke="#222" stroke-width="1.5"/>')

    # Y grid.
    for tick in nice_ticks(y_max):
        y = y_pos(tick)
        items.append(f'<line x1="{left}" y1="{y:.2f}" x2="{left + plot_w}" y2="{y:.2f}" stroke="#e5e5e5"/>')
        items.append(f'<text x="{left - 10}" y="{y + 4:.2f}" text-anchor="end" font-family="Arial" font-size="12">{tick:.3g}</text>')

    # X ticks.
    for p in process_values:
        x = x_pos(p)
        items.append(f'<line x1="{x:.2f}" y1="{top + plot_h}" x2="{x:.2f}" y2="{top + plot_h + 6}" stroke="#222"/>')
        items.append(f'<text x="{x:.2f}" y="{top + plot_h + 24}" text-anchor="middle" font-family="Arial" font-size="13">{p}</text>')

    items.append(f'<text x="{left + plot_w / 2}" y="{height - 24}" text-anchor="middle" font-family="Arial" font-size="15">Число MPI-процессов</text>')
    items.append(f'<text x="20" y="{top + plot_h / 2}" text-anchor="middle" font-family="Arial" font-size="15" transform="rotate(-90 20 {top + plot_h / 2})">{html.escape(y_label)}</text>')

    # Lines and points.
    for idx, (n, rows) in enumerate(data.items()):
        color = COLORS[idx]
        dash = LINE_STYLES[idx]
        coords = " ".join(f"{x_pos(row['processes']):.2f},{y_pos(row[metric]):.2f}" for row in rows)
        items.append(f'<polyline fill="none" stroke="{color}" stroke-width="2.6" stroke-dasharray="{dash}" points="{coords}"/>')
        for row in rows:
            x = x_pos(row["processes"])
            y = y_pos(row[metric])
            value = row[metric]
            items.append(f'<circle cx="{x:.2f}" cy="{y:.2f}" r="5" fill="{color}"><title>N={n}, p={row["processes"]}, {metric}={value:.6f}</title></circle>')

    # Legend.
    legend_x = left + plot_w + 34
    legend_y = top + 18
    items.append(f'<text x="{legend_x}" y="{legend_y - 10}" font-family="Arial" font-size="14" font-weight="bold">Размер графа</text>')
    for idx, n in enumerate(data):
        color = COLORS[idx]
        dash = LINE_STYLES[idx]
        y = legend_y + idx * 28
        items.append(f'<line x1="{legend_x}" y1="{y}" x2="{legend_x + 28}" y2="{y}" stroke="{color}" stroke-width="3" stroke-dasharray="{dash}"/>')
        items.append(f'<circle cx="{legend_x + 14}" cy="{y}" r="4" fill="{color}"/>')
        items.append(f'<text x="{legend_x + 38}" y="{y + 5}" font-family="Arial" font-size="14">N = {n}</text>')

    items.append('</svg>')
    out_path.write_text("\n".join(items), encoding="utf-8")


def write_svg_charts(data, out_dir: Path):
    out_dir.mkdir(parents=True, exist_ok=True)
    svg_chart(data, "time", "Время выполнения алгоритма Дейкстры", "Среднее время, с", out_dir / "time.svg")
    svg_chart(data, "speedup", "Ускорение MPI-реализации", "Ускорение", out_dir / "speedup.svg")
    svg_chart(data, "efficiency", "Эффективность MPI-реализации", "Эффективность", out_dir / "efficiency.svg")


def main() -> int:
    parser = argparse.ArgumentParser(description="Generate SVG charts from a summary CSV")
    parser.add_argument("summary", type=Path)
    parser.add_argument("--output-dir", type=Path, default=Path("results"),
                        help="parent directory for charts/ and plot_data/ (default: results)")
    args = parser.parse_args()

    data = points(args.summary)
    if not data or len(data) > len(COLORS):
        parser.error("summary must contain between 1 and 3 graph sizes")
    plot_data_dir = args.output_dir / "plot_data"
    chart_dir = args.output_dir / "charts"

    write_dat_files(data, plot_data_dir)
    write_svg_charts(data, chart_dir)

    print(f"Plot data written to {plot_data_dir}/")
    print(f"SVG charts written to {chart_dir}/")
    print(f"- {chart_dir / 'time.svg'}")
    print(f"- {chart_dir / 'speedup.svg'}")
    print(f"- {chart_dir / 'efficiency.svg'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

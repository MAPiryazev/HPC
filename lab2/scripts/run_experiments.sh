#!/usr/bin/env bash
set -euo pipefail

VERTICES=${VERTICES:-4000}
DENSITY=${DENSITY:-0.25}
SEED=${SEED:-1}
MAX_WEIGHT=${MAX_WEIGHT:-100}
PROCS=${PROCS:-"1 2 4 8"}
REPEATS=${REPEATS:-3}
OUT=${OUT:-results/cpp/experiment.csv}
PROGRAM=${PROGRAM:-./dijkstra_mpi_cpp}

make all
mkdir -p "$(dirname "$OUT")"
if [[ -e "$OUT" ]]; then
    echo "Refusing to overwrite existing results: $OUT (choose a new OUT)" >&2
    exit 1
fi

printf "vertices,processes,density,max_weight,source,seed,time_sec,checksum,verified,repeat\n" > "$OUT"

for p in $PROCS; do
    for r in $(seq 1 "$REPEATS"); do
        echo "Run: processes=$p repeat=$r" >&2
        mpirun -np "$p" "$PROGRAM" \
            -n "$VERTICES" \
            -d "$DENSITY" \
            -w "$MAX_WEIGHT" \
            --seed "$SEED" \
            | awk -v repeat="$r" 'NR == 2 { print $0 "," repeat }' >> "$OUT"
    done
done

python3 scripts/summarize_results.py "$OUT"

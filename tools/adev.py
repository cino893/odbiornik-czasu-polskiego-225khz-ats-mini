#!/usr/bin/env python3
"""Allan deviation, time deviation, and peak-to-peak jitter from a CSV log.

Expected columns, with a header:
  t_s,phase_s
or
  CSV,phase_ns,...

This script does not claim a hardware measurement. It only reduces a log
that the radio already wrote.
"""

import csv
import math
import sys


def load_phase(path):
    times = []
    phases = []
    with open(path, newline="") as fh:
        sample = fh.read()
    lines = [ln.strip() for ln in sample.splitlines() if ln.strip()]
    if not lines:
        return times, phases
    if lines[0].startswith("CSV,"):
        for i, ln in enumerate(lines):
            parts = ln.split(",")
            if len(parts) < 2 or parts[0] != "CSV":
                continue
            field = parts[1]
            if field.startswith("phase_ns="):
                field = field.split("=", 1)[1]
            phases.append(float(field) * 1e-9)
            times.append(float(i))
        return times, phases
    rows = list(csv.DictReader(lines))
    for row in rows:
        times.append(float(row["t_s"]))
        phases.append(float(row["phase_s"]))
    return times, phases


def allan(phases, dt, m):
    tau = m * dt
    n = len(phases)
    if n < 2 * m + 1 or tau <= 0:
        return None
    acc = 0.0
    count = 0
    for i in range(n - 2 * m):
        d = phases[i + 2 * m] - 2.0 * phases[i + m] + phases[i]
        acc += d * d
        count += 1
    if count == 0:
        return None
    return math.sqrt(acc / (2.0 * count)) / tau


def main():
    if len(sys.argv) != 2:
        print("usage: adev.py log.csv", file=sys.stderr)
        return 2
    times, phases = load_phase(sys.argv[1])
    if len(phases) < 3:
        print("need at least 3 samples", file=sys.stderr)
        return 1
    dt = 1.0
    if len(times) >= 2 and times[-1] > times[0]:
        dt = (times[-1] - times[0]) / (len(times) - 1)
    jitter = max(phases) - min(phases)
    print(f"samples {len(phases)}")
    print(f"jitter_pp_s {jitter:.12e}")
    m = 1
    while m * 2 < len(phases):
        adev = allan(phases, dt, m)
        if adev is not None:
            tdev = adev * (m * dt) / math.sqrt(3.0)
            print(f"tau_s {m * dt:.6g} adev {adev:.12e} tdev_s {tdev:.12e}")
        m *= 2
    return 0


if __name__ == "__main__":
    sys.exit(main())

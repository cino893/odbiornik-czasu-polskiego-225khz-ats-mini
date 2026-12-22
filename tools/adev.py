#!/usr/bin/env python3
"""Allan deviation, time deviation, and peak-to-peak jitter from a CSV log.

Expected columns, with a header:
  t_s,phase_s
or radio lines:
  CSV,sample=<n>,local_ns=<ns>,loop_phase_ns=<ns>,...

loop_phase_ns is the output clock minus the radio's own model. An ADEV
computed from it describes that loop. It is not the stability of the
clock against UTC, and it is not a hardware measurement.

Non-CSV lines are skipped, including a log that starts with another line.
"""

import csv
import math
import sys


def csv_field(parts, name):
    prefix = name + "="
    for part in parts:
        if part.startswith(prefix):
            return part.split("=", 1)[1]
    return None


def load_phase(path):
    times = []
    phases = []
    samples = []
    with open(path, newline="") as fh:
        sample = fh.read()
    lines = [ln.strip() for ln in sample.splitlines() if ln.strip()]
    csv_lines = [ln for ln in lines if ln.startswith("CSV,")]
    if csv_lines:
        for ln in csv_lines:
            parts = ln.split(",")
            phase = csv_field(parts, "loop_phase_ns")
            local = csv_field(parts, "local_ns")
            number = csv_field(parts, "sample")
            if phase is None or local is None:
                continue
            phases.append(float(phase) * 1e-9)
            times.append(float(local) * 1e-9)
            samples.append(int(number) if number is not None else len(samples) + 1)
        return times, phases, samples
    rows = list(csv.DictReader(lines))
    for i, row in enumerate(rows):
        times.append(float(row["t_s"]))
        phases.append(float(row["phase_s"]))
        samples.append(i + 1)
    return times, phases, samples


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
    print("warning: loop_phase_ns is the output minus the radio model; "
          "this ADEV describes the loop, not clock stability against UTC")
    times, phases, samples = load_phase(sys.argv[1])
    if len(phases) < 3:
        print("need at least 3 samples", file=sys.stderr)
        return 1
    dt = 1.0
    if len(times) >= 2 and times[-1] > times[0]:
        dt = (times[-1] - times[0]) / (len(times) - 1)
    jitter = max(phases) - min(phases)
    print(f"samples {len(phases)}")
    print(f"sample_first {samples[0]} sample_last {samples[-1]}")
    print(f"dt_s {dt:.12e}")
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

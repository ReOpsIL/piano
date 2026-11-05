#!/usr/bin/env python3
"""Fit the per-key bridge admittance (prompt-sound decay) to reference instruments.

The prompt decay of a unison is set mostly by how much energy the strings lose into the
bridge (kAdmittanceScale in CalibrationData.h). This tool compares the early decay rate of
partials 1-6 (compare.py's early window) between the engine and every reference note of the
selected sources, takes the median ratio per note, pools notes within +-5 semitones around each
breakpoint (median of log ratios) and scales the breakpoint accordingly (with damping, so a
couple of iterations converge). Using six partials rather than the fundamental alone matters:
recorded bass fundamentals are weak and noisy, and fitting them alone made the bass prompt
decay ~3x too slow.

Usage:
  python3 -P tools/analysis/fit_admittance.py [--sources pianoteq_ny_d:mf,iowa_mis:mf,salamander_v3:v8]
                                              [--apply] [--step 0.85]
"""
from __future__ import annotations

import argparse
import json
import math
import os
import re
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
CALIB = os.path.join(ROOT, "engine", "src", "model", "CalibrationData.h")
PARTIALS = ("1", "2", "3", "4", "6")
BREAKPOINTS = list(range(21, 109, 6)) + [108]


def read_table() -> tuple[list[float], list[float]]:
    text = open(CALIB).read()
    xs = [float(v) for v in re.search(r"kAdmittanceMidi\[\]\s*=\s*\{([^}]*)\}", text).group(1).split(",")]
    ys = [float(v) for v in re.search(r"kAdmittanceScale\[\]\s*=\s*\{([^}]*)\}", text).group(1).split(",")]
    return xs, ys


def write_table(xs: list[float], ys: list[float]) -> None:
    text = open(CALIB).read()
    text = re.sub(r"(kAdmittanceMidi\[\]\s*=\s*\{)[^}]*(\})", lambda m: m.group(1) + ", ".join(f"{x:g}" for x in xs) + m.group(2), text)
    text = re.sub(r"(kAdmittanceScale\[\]\s*=\s*\{)[^}]*(\})", lambda m: m.group(1) + ", ".join(f"{y:.3f}" for y in ys) + m.group(2), text)
    open(CALIB, "w").write(text)


def note_ratios(json_path: str) -> list[tuple[int, float]]:
    out = []
    for e in json.load(open(json_path)):
        r, m = e["reference"]["decay_early"], e["model"]["decay_early"]
        ratios = [r[k] / m[k] for k in PARTIALS
                  if k in r and k in m and np.isfinite(r[k]) and np.isfinite(m[k]) and r[k] > 0.5 and m[k] > 0.5]
        if len(ratios) >= 2:
            out.append((e["reference"]["midi"], float(np.median(ratios))))
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sources", default="pianoteq_ny_d:mf,iowa_mis:mf,iowa_mis:ff,salamander_v3:v8,salamander_v3:v16")
    ap.add_argument("--apply", action="store_true")
    ap.add_argument("--step", type=float, default=0.85, help="damping exponent for the correction")
    a = ap.parse_args()

    samples: list[tuple[int, float]] = []
    with tempfile.TemporaryDirectory() as tmp:
        for spec in a.sources.split(","):
            source, dyn = spec.split(":")
            out = os.path.join(tmp, f"{source}_{dyn}.json")
            subprocess.run([sys.executable, "-P", os.path.join(HERE, "compare.py"), "--source", source, "--dyn", dyn,
                            "--seconds", "4.4", "--json", out, "--out", os.path.join(tmp, "r.md")],
                           check=True, capture_output=True)
            got = note_ratios(out)
            samples += got
            print(f"{spec}: {len(got)} notes", file=sys.stderr)

    old_x, old_y = read_table()
    new_y = []
    print("breakpoint  notes  ref/model decay ratio  old scale  new scale")
    for b in BREAKPOINTS:
        near = [math.log(r) for m, r in samples if abs(m - b) <= 5]
        old = float(np.interp(b, old_x, old_y))
        if not near:
            new_y.append(old)
            print(f"  MIDI {b:3d}     0          —             {old:6.3f}    {old:6.3f}")
            continue
        factor = float(np.clip(math.exp(np.median(near)), 1 / 3, 3))
        new = old * factor ** a.step
        new_y.append(new)
        print(f"  MIDI {b:3d}   {len(near):4d}        x{factor:5.2f}           {old:6.3f}    {new:6.3f}")
    if a.apply:
        write_table([float(b) for b in BREAKPOINTS], new_y)
        print(f"wrote {CALIB}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

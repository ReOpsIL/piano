#!/usr/bin/env python3
"""Loudness check of the whole factory library.

Renders the same phrase (a mezzo-forte four-note chord, held 2 s) with every factory preset
and reports RMS and peak level. Presets more than --tolerance dB away from the library median
are flagged, so gain staging stays consistent when browsing the library.

Usage: python3 -P tools/analysis/preset_levels.py [--tolerance 3]
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
from pianoanalysis.audio import load_channels  # noqa: E402

RENDER = os.path.join(ROOT, "build", "engine", "hk_render")
PRESETS = os.path.join(ROOT, "engine", "src", "core", "Presets.cpp")


def preset_names() -> list[tuple[str, str]]:
    text = open(PRESETS).read()
    # P(name, category, ...) is one sound; L(name, description, ...) is a layered patch. The order
    # must match the engine's, because presets are rendered by index.
    rows = []
    for kind, name, second in re.findall(r'\b([PL])\("([^"]+)",\s*"([^"]+)"', text):
        rows.append((name, second if kind == "P" else "Layers & Splits"))
    return rows


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--tolerance", type=float, default=3.0)
    args = ap.parse_args()
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        for i, (name, category) in enumerate(preset_names()):
            out = os.path.join(tmp, f"p{i}.wav")
            subprocess.run([RENDER, "--out", out, "--preset", str(i), "--notes", "48:0.6,60:0.6,64:0.6,67:0.6",
                            "--hold", "2", "--tail", "0.5"], check=True, capture_output=True)
            x, fs = load_channels(out)
            seg = x[: int(2.0 * fs)]
            rms = 10 * np.log10(np.mean(seg ** 2) + 1e-20)
            peak = 20 * np.log10(np.max(np.abs(x)) + 1e-12)
            rows.append((name, category, rms, peak))
    median = float(np.median([r[2] for r in rows]))
    bad = 0
    for name, category, rms, peak in rows:
        flag = abs(rms - median) > args.tolerance or peak > -0.5
        bad += flag
        print(f"{'!!' if flag else '  '} {category:20s} {name:24s} rms {rms:6.1f} dB ({rms - median:+5.1f})  peak {peak:6.1f} dBFS")
    print(f"\nmedian rms {median:.1f} dB, {bad} preset(s) outside +-{args.tolerance} dB or near clipping")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())

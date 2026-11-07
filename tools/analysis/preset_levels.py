#!/usr/bin/env python3
"""Loudness check of the whole factory library.

Renders a phrase with every factory preset and reports its level and peak. Presets more than
--tolerance dB away from the library median are flagged, so gain staging stays consistent when
browsing the library.

Most presets hold a mezzo-forte four-note chord. A held chord says little about the Bass & Leads
category, whose patches often play one note at a time, so those play a short line in their own
register. The level is gated: it is the mean of the loudest half of the 100 ms frames, as loudness
meters do. A plain average over 2 s would call a plucked sound quiet because it stops early.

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
    # P(name, category, ...) is one sound; L(name, description, ...) is a layered patch, and
    # T(name, category, ...) one with its own category. The order
    # must match the engine's, because presets are rendered by index.
    rows = []
    for kind, name, second in re.findall(r'\b([PLT])\("([^"]+)",\s*"([^"]+)"', text):
        rows.append((name, "Layers & Splits" if kind == "L" else second))
    return rows


CHORD = ["--notes", "48:0.6,60:0.6,64:0.6,67:0.6", "--hold", "2", "--tail", "0.5"]
BASS_LINE = ["--seq", "0.0:36:0.6:0.4,0.5:43:0.6:0.4,1.0:48:0.6:0.4,1.5:43:0.6:0.4", "--tail", "0.5"]
GROOVE = ["--seq", "0.0:36:0.7:0.1,0.0:42:0.5:0.1,0.25:42:0.4:0.1,0.5:38:0.7:0.1,0.5:42:0.5:0.1,0.75:42:0.4:0.1,"
          "1.0:36:0.7:0.1,1.0:42:0.5:0.1,1.25:42:0.4:0.1,1.5:38:0.7:0.1,1.5:42:0.5:0.1,1.75:42:0.4:0.1", "--tail", "0.5"]
LEAD_LINE = ["--seq", "0.0:60:0.6:0.45,0.5:64:0.6:0.45,1.0:67:0.6:0.45,1.5:72:0.6:0.45", "--tail", "0.5"]


# Silent on its own by design: it is a cloud of whatever the other parts play.


BASSES = {"Rubber Bass", "Round Mono", "Soft Sub", "Square Bass", "Acid Line", "Reso Square", "Slap Machine"}


def phrase_for(name: str, category: str) -> list[str]:
    if category == "Drums":
        return GROOVE
    if category == "Basses":
        return BASS_LINE
    if category != "Bass & Leads":
        return CHORD
    return BASS_LINE if "Bass" in name or name in BASSES else LEAD_LINE


def gated_level(x: np.ndarray, fs: float) -> float:
    """Mean power of the loudest half of the 100 ms frames, in dB."""
    mono = x.reshape(-1) if x.ndim == 1 else x
    hop = int(0.1 * fs)
    power = np.array([np.mean(mono[i:i + hop] ** 2) for i in range(0, max(1, len(mono) - hop), hop)])
    loud = np.sort(power)[len(power) // 2:]
    return 10 * np.log10(np.mean(loud) + 1e-20)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--tolerance", type=float, default=3.0)
    args = ap.parse_args()
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        for i, (name, category) in enumerate(preset_names()):
            out = os.path.join(tmp, f"p{i}.wav")
            subprocess.run([RENDER, "--out", out, "--preset", str(i), *phrase_for(name, category)],
                           check=True, capture_output=True)
            x, fs = load_channels(out)
            seg = x[: int(2.0 * fs)]
            rms = gated_level(seg, fs)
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

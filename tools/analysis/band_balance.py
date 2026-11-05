#!/usr/bin/env python3
"""Spectral balance (1/3-octave bands) of engine renders vs. reference recordings.

For each selected reference note, render the same key at a matched velocity (room and noises
off), compute 1/3-octave band levels relative to the total energy in two windows (attack
0-0.5 s, sustain 0.5-2 s), and print the per-band difference (model - reference) averaged
over all notes. Positive = the model has too much energy in that band.

Usage: python3 -P tools/analysis/band_balance.py [--max-midi 59] [--source iowa_mis,salamander_v3]
"""
from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
import tempfile

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
from pianoanalysis.audio import find_onset, load_mono  # noqa: E402

RENDER = os.path.join(ROOT, "build", "engine", "hk_render")
VELOCITY = {"pp": 0.3, "mf": 0.6, "ff": 0.9, "v4": 0.25, "v8": 0.5, "v12": 0.75, "v16": 1.0}
CENTERS = 1000.0 * 2.0 ** (np.arange(-14, 10) / 3.0)  # ~40 Hz ... 8 kHz


def bands(x: np.ndarray, fs: int, t0: float, t1: float) -> np.ndarray:
    seg = x[int(t0 * fs): int(t1 * fs)]
    spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / fs)
    e = np.array([spec[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() for c in CENTERS]) + 1e-30
    return 10 * np.log10(e / e.sum())


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--max-midi", type=int, default=59)
    ap.add_argument("--min-midi", type=int, default=21)
    ap.add_argument("--source", default="iowa_mis,salamander_v3")
    ap.add_argument("--param", action="append", default=[])
    args = ap.parse_args()
    manifest = json.load(open(os.path.join(ROOT, "reference", "manifest.json")))
    sources = set(args.source.split(","))
    entries = [e for e in manifest if e["source"] in sources and args.min_midi <= e["midi"] <= args.max_midi
               and (e.get("velocity_layer") in (8, 16) or e["dynamic"] in ("mf", "ff"))]
    diffs = {"attack": [], "sustain": []}
    with tempfile.TemporaryDirectory() as tmp:
        for e in entries:
            dyn = f"v{e['velocity_layer']}" if e.get("velocity_layer") else e["dynamic"]
            x, fs = load_mono(os.path.join(ROOT, "reference", e["wav_path"]))
            x = x[find_onset(x, fs):]
            out = os.path.join(tmp, "m.wav")
            cmd = [RENDER, "--out", out, "--notes", f"{e['midi']}:{VELOCITY[dyn]}", "--hold", "2.5", "--tail", "0",
                   "--param", "reverb_mix=0", "--param", "mechanical_noise=0"]
            for p in args.param:
                cmd += ["--param", p]
            subprocess.run(cmd, check=True, capture_output=True)
            m, mfs = load_mono(out)
            m = m[find_onset(m, mfs):]
            for name, (t0, t1) in {"attack": (0.0, 0.5), "sustain": (0.5, 2.0)}.items():
                diffs[name].append(bands(m, mfs, t0, t1) - bands(x, fs, t0, t1))
    print(f"{len(entries)} reference notes, MIDI {args.min_midi}-{args.max_midi}; model - reference (dB), band levels re. total")
    print("band Hz   " + "  ".join(f"{c:6.0f}" for c in CENTERS))
    for name, d in diffs.items():
        print(f"{name:9s} " + "  ".join(f"{v:+6.1f}" for v in np.median(np.array(d), axis=0)))
    return 0


if __name__ == "__main__":
    sys.exit(main())

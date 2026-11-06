#!/usr/bin/env python3
"""Scan all 88 keys for timbre-evolution anomalies (consistency check).

For each key, renders a mezzo-forte note (room and noises off) and measures how the
spectrum evolves: a real piano note always gets *darker* as it decays (higher partials die
faster). A note whose tail is brighter than its attack, or whose late sound is dominated by
one high partial, rings metallically ("springy", steel-string-like). Also reports the
partial whose energy decays slowest relative to the fundamental.

Usage: python3 -P tools/analysis/key_scan.py [--param id=value ...] [--json out.json]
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
from pianoanalysis.audio import load_channels, load_mono  # noqa: E402
from pianoanalysis.partials import partial_envelope  # noqa: E402

RENDER = os.path.join(ROOT, "build", "engine", "hk_render")


def key_design(midi: int, params: list[str]) -> tuple[float, float]:
    """f0 and B of a key from hk_render --info."""
    cmd = [RENDER, "--out", os.devnull, "--notes", f"{midi}:0.6", "--hold", "0.01", "--tail", "0", "--info"]
    for p in params:
        cmd += ["--param", p]
    out = subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
    f0 = float(out.split("f0 ")[1].split(" Hz")[0])
    b = float(out.split(", B ")[1].split(",")[0])
    return f0, b


def centroid(x: np.ndarray, fs: int) -> float:
    """Spectral centroid of a stereo segment, from the spectra of both channels."""
    window = np.hanning(len(x)).reshape(-1, 1)
    spec = np.abs(np.fft.rfft(x * window, axis=0)).mean(axis=1)
    f = np.fft.rfftfreq(len(x), 1 / fs)
    return float(np.sum(f * spec) / (np.sum(spec) + 1e-30))


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--param", action="append", default=[])
    ap.add_argument("--json", default=None)
    args = ap.parse_args()
    base = ["reverb_mix=0", "mechanical_noise=0", "hammer_knock=0"] + args.param
    rows = []
    with tempfile.TemporaryDirectory() as tmp:
        for midi in range(21, 109):
            out = os.path.join(tmp, "k.wav")
            cmd = [RENDER, "--out", out, "--notes", f"{midi}:0.6", "--hold", "3", "--tail", "0"]
            for p in base:
                cmd += ["--param", p]
            subprocess.run(cmd, check=True, capture_output=True)
            x, fs = load_mono(out)
            f0, b = key_design(midi, base)
            channels, _ = load_channels(out)
            early = centroid(channels[int(0.05 * fs): int(0.35 * fs)], fs)
            late = centroid(channels[int(1.5 * fs): int(2.5 * fs)], fs)
            # Per-partial level drop from attack to 2 s; find partials that outlive the fundamental.
            drops = []
            for k in range(1, 16):
                fk = k * f0 * np.sqrt(1 + b * k * k)
                if fk > 9000:
                    break
                t, env = partial_envelope(x, fs, fk)
                # Reference after the attack transient: in the deep bass the soundboard's own low
                # resonance briefly dominates the weak fundamental during the first ~200 ms.
                a = env[(t > 0.3) & (t < 0.5)].mean()
                l = env[(t > 1.8) & (t < 2.2)].mean()
                drops.append((k, a, a - l))
            fund_drop = drops[0][2]
            # Strong partials (within 30 dB of the loudest at the attack) that decay slower than the fundamental.
            loud = max(d[1] for d in drops)
            # (A fundamental decaying a few dB faster than partials 2-3 is normal in the bass.)
            outliers = [(k, round(fund_drop - d, 1)) for k, a, d in drops[1:] if a > loud - 30 and d < fund_drop - 10]
            rows.append({"midi": midi, "early_centroid": early, "late_centroid": late,
                         "brightening": late / early, "slow_partials": outliers})
    for r in rows:
        flag = "!!" if r["brightening"] > 1.15 or r["slow_partials"] else "  "
        print(f"{flag} midi {r['midi']:3d}  centroid {r['early_centroid']:6.0f} -> {r['late_centroid']:6.0f} Hz "
              f"(x{r['brightening']:.2f})  partials outliving the fundamental by >10 dB: {r['slow_partials']}")
    bad = sum(1 for r in rows if r["brightening"] > 1.15 or r["slow_partials"])
    print(f"\n{bad} of 88 keys flagged")
    if args.json:
        json.dump(rows, open(args.json, "w"), indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Reviews every factory patch for what can be measured without ears.

It cannot say a patch is good. It says which ones are broken, and which two sound the same, so that
listening time goes where it is needed. Flags:

  silent     nothing comes out
  clipping   the peak reaches the limiter
  dc         a lasting offset, which eats headroom and thumps
  stuck      still loud long after release, on a patch that is not meant to hold
  late       takes more than half a second to speak, on a patch not tagged as slow
  twin       almost the same spectrum and envelope as an earlier patch in its category

Usage: python3 -P tools/analysis/library_check.py [--twin-distance 1.2] [--only "Category"]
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
SLOW_TAGS = {"pad", "ambient", "swell", "sweep", "evolving", "drone", "texture", "sparse", "particles", "live", "hold", "arp"}
HOLDING_TAGS = SLOW_TAGS | {"ambience", "reverb", "hall", "cathedral", "echo", "bell", "tubular", "sustain", "film"}


def presets() -> list[tuple[str, str, set[str]]]:
    text = open(PRESETS).read()
    rows = []
    for kind, name, second, third, tags in re.findall(
            r'\b([PLT])\("([^"]+)",\s*"([^"]+)",\s*"([^"]*)"(?:,\s*"([^"]*)")?', text):
        if kind == "L":
            rows.append((name, "Layers & Splits", set(third.split(","))))
        else:
            rows.append((name, second, set(tags.split(","))))
    return rows


def fingerprint(x: np.ndarray, fs: int) -> np.ndarray:
    """Band levels over three moments of the note, in dB, level removed.

    A mono sum, so patches that differ only in stereo or in motion can read as twins. They are
    worth a listen, not necessarily a change.
    """
    mono = x.mean(axis=1)
    out = []
    for start, end in ((0.0, 0.25), (0.25, 1.0), (1.0, 2.0)):
        seg = mono[int(start * fs):int(end * fs)]
        spectrum = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
        freqs = np.fft.rfftfreq(len(seg), 1 / fs)
        edges = np.geomspace(60, 12000, 19)
        out.extend(10 * np.log10(spectrum[(freqs >= a) & (freqs < b)].sum() + 1e-12) for a, b in zip(edges, edges[1:]))
    v = np.array(out)
    return v - v.mean()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--twin-distance", type=float, default=1.2, help="mean dB difference that counts as a twin")
    ap.add_argument("--only", default="")
    args = ap.parse_args()

    rows = presets()
    flags: dict[str, list[str]] = {}
    prints: dict[str, list[tuple[str, np.ndarray]]] = {}
    with tempfile.TemporaryDirectory() as tmp:
        for index, (name, category, tags) in enumerate(rows):
            if args.only and category != args.only:
                continue
            out = os.path.join(tmp, "p.wav")
            # A kit is heard in a groove: its keys are separate drums, so a chord says nothing about it.
            phrase = (["--seq", ",".join(f"{t * 0.25}:{n}:0.7:0.1" for t in range(8) for n in ([36, 42] if t % 4 == 0 else [38, 42] if t % 4 == 2 else [42]))]
                      if category == "Drums" else ["--notes", "48:0.7,60:0.7,64:0.7,67:0.7", "--hold", "2"])
            subprocess.run([RENDER, "--out", out, "--preset", str(index), *phrase, "--tail", "3"], check=True, capture_output=True)
            x, fs = load_channels(out)
            found = []
            peak = float(np.max(np.abs(x)))
            if peak < 1e-4:
                found.append("silent")
            if peak > 0.95:
                found.append(f"clipping ({peak:.2f})")
            dc = float(np.abs(x[int(0.5 * fs):int(2 * fs)].mean(axis=0)).max())
            if dc > 0.01:
                found.append(f"dc ({dc:.3f})")
            held = np.sqrt(np.mean(x[int(0.3 * fs):int(1.8 * fs)] ** 2))
            tail = np.sqrt(np.mean(x[int(4.5 * fs):int(5 * fs)] ** 2))
            if not tags & HOLDING_TAGS and tail > 0.25 * held and held > 1e-4:
                found.append(f"stuck ({20 * np.log10(tail / held):.0f} dB)")
            envelope = np.abs(x).max(axis=1)
            if peak > 1e-4:
                onset = int(np.argmax(envelope > 0.25 * peak)) / fs
                if onset > 0.5 and not tags & SLOW_TAGS:
                    found.append(f"late ({onset:.2f} s)")
            if peak > 1e-4:
                print_now = fingerprint(x, fs)
                for other, other_print in prints.get(category, []):
                    distance = float(np.mean(np.abs(print_now - other_print)))
                    if distance < args.twin_distance:
                        found.append(f"twin of {other} ({distance:.1f} dB)")
                prints.setdefault(category, []).append((name, print_now))
            if found:
                flags[name] = found
                print(f"!! {category:20s} {name:28s} {'; '.join(found)}", flush=True)
    print(f"\n{len(rows)} patches, {len(flags)} flagged")
    return 1 if flags else 0


if __name__ == "__main__":
    sys.exit(main())

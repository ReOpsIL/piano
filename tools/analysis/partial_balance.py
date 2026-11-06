#!/usr/bin/env python3
"""Partial-by-partial balance of the bass against the reference pianos.

For each key, measures the level of partials 1..N in the attack and reports each as a share of the
note's total, so loudness differences between recordings do not matter. "The fundamental is too
strong" can mean it is loud or that the partials above it are weak, and the fixes are opposite: this
table shows which.

Usage: python3 -P tools/analysis/partial_balance.py [--dyn mf] [--velocity 0.6] [--param id=value ...]
"""
from __future__ import annotations

import argparse
import math
import os
import subprocess
import sys
import tempfile
import wave

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
RENDER = os.path.join(ROOT, "build", "engine", "hk_render")
NAMES = ["C", "Cs", "D", "Ds", "E", "F", "Fs", "G", "Gs", "A", "As", "B"]
KEYS = [21, 24, 27, 30, 33, 36, 39, 42, 45, 48, 51, 54, 57, 60]
PARTIALS = 8


def load_mono(path: str) -> tuple[np.ndarray, int]:
    with wave.open(path, "rb") as w:
        fs, n, ch, width = w.getframerate(), w.getnframes(), w.getnchannels(), w.getsampwidth()
        raw = w.readframes(n)
    x = np.frombuffer(raw, dtype="<i2").astype(float) / 32768.0 if width == 2 else None
    if width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3)
        v = (b[:, 0].astype(np.int32) | (b[:, 1].astype(np.int32) << 8) | (b[:, 2].astype(np.int32) << 16))
        x = ((v ^ 0x800000) - 0x800000) / 8388608.0
    if width == 4:
        x = np.frombuffer(raw, dtype="<i4").astype(float) / 2147483648.0
    return x.reshape(-1, ch).mean(axis=1), fs


def load_any(path: str) -> tuple[np.ndarray, int]:
    """WAV reader that also handles the 32-bit float files hk_render writes."""
    with open(path, "rb") as f:
        head = f.read(64)
    if head[20:22] == b"\x03\x00":  # IEEE float
        data = open(path, "rb").read()
        i = data.find(b"data")
        size = int.from_bytes(data[i + 4:i + 8], "little")
        channels = int.from_bytes(head[22:24], "little")
        fs = int.from_bytes(head[24:28], "little")
        x = np.frombuffer(data[i + 8:i + 8 + size], dtype="<f4").astype(float)
        return x.reshape(-1, channels).mean(axis=1), fs
    return load_mono(path)


def partial_levels(x: np.ndarray, fs: int, midi: int) -> np.ndarray | None:
    """Power of partials 1..N in the attack, as a share of their total, in dB."""
    onset = int(np.argmax(np.abs(x) > 0.1 * np.max(np.abs(x))))
    start, length = onset + int(0.03 * fs), int(0.35 * fs)
    segment = x[start:start + length]
    if len(segment) < length:
        return None
    window = np.hanning(len(segment))
    spectrum = np.abs(np.fft.rfft(segment * window, 8 * len(segment)))
    hz = np.fft.rfftfreq(8 * len(segment), 1.0 / fs)
    f0 = 440.0 * 2 ** ((midi - 69) / 12)
    power = []
    for n in range(1, PARTIALS + 1):
        # Partials run sharp of n f0: follow them with a search wide enough for a bass string.
        mask = (hz > (n + 0.02 * n * n / PARTIALS - 0.3) * f0) & (hz < (n * 1.02 + 0.3) * f0)
        power.append(np.max(spectrum[mask]) ** 2)
    power = np.array(power)
    return 10 * np.log10(power / power.sum())


def reference(source: str, midi: int, dyn: str) -> str | None:
    octave = midi // 12 - 1
    name = f"{NAMES[midi % 12]}{octave}"
    for suffix in ({"mf": ["mf", "v8"], "ff": ["ff", "v12"]}[dyn]):
        path = os.path.join(ROOT, "reference", source, "wav", f"{name}_{suffix}.wav")
        if os.path.exists(path):
            return path
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dyn", default="mf", choices=["mf", "ff"])
    ap.add_argument("--velocity", type=float, default=0.6)
    ap.add_argument("--param", action="append", default=[])
    ap.add_argument("--all", action="store_true", help="every key from A0 to C3, against the Model D only")
    args = ap.parse_args()

    sources = ["pianoteq_ny_d", "salamander", "iowa"]
    keys = KEYS
    if args.all:  # the only reference with all 88 keys
        sources, keys = ["pianoteq_ny_d"], list(range(21, 49))
    labels = {"pianoteq_ny_d": "Model D", "salamander": "Yamaha", "iowa": "Stwy B"}
    print(f"Share of the note in partials 1-{PARTIALS}, attack, {args.dyn}. Fundamental (p1) and p2..p5 in dB.")
    print(f"{'key':>4}  {'p1 vs strongest':^34}  model minus mean of references, by partial")
    print(f"{'':>4}  {'model':>7}" + "".join(f"{labels[s]:>9}" for s in sources) + "   " +
          "".join(f"{'p' + str(n):>7}" for n in range(1, 7)))
    totals = []
    with tempfile.TemporaryDirectory() as tmp:
        for midi in keys:
            out = os.path.join(tmp, f"{midi}.wav")
            command = [RENDER, "--out", out, "--preset", "Concert Grand", "--param", "reverb_mix=0",
                       "--notes", f"{midi}:{args.velocity}", "--hold", "1.0", "--tail", "0.1"]
            for p in args.param:
                command += ["--param", p]
            subprocess.run(command, check=True, capture_output=True)
            model = partial_levels(*load_any(out), midi)
            refs = {}
            for source in sources:
                path = reference(source, midi, args.dyn)
                if path:
                    levels = partial_levels(*load_any(path), midi)
                    if levels is not None:
                        refs[source] = levels
            if model is None or not refs:
                continue
            mean = np.mean(list(refs.values()), axis=0)
            diff = model - mean
            totals.append(diff)
            top = lambda v: v[0] - v.max()
            name = NAMES[midi % 12].replace("s", "#") + str(midi // 12 - 1)
            print(f"{name:>4}  {top(model):7.1f}" + "".join(
                f"{top(refs[s]):9.1f}" if s in refs else f"{'-':>9}" for s in sources) + "   " +
                "".join(f"{d:7.1f}" for d in diff[:6]))
    mean = np.mean(totals, axis=0)
    spread = np.std(totals, axis=0)
    pad = " " * (9 * len(sources))
    print(f"{'mean':>4}  {'':7}" + pad + "   " + "".join(f"{d:7.1f}" for d in mean[:6]))
    print(f"{'+-':>4}  {'':7}" + pad + "   " + "".join(f"{d:7.1f}" for d in spread[:6]))
    return 0


if __name__ == "__main__":
    sys.exit(main())

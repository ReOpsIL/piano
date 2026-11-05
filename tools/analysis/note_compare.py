#!/usr/bin/env python3
"""In-depth comparison of two recordings/renders of the same piano note.

Reports, side by side (A vs. B) and as differences:
  1. level and envelope: peak, loudness in windows, overall decay rate (early / late)
  2. spectral balance: 1/3-octave band levels in the attack, early and late sustain
  3. partial by partial: inharmonicity, tuning offset, attack level, prompt/aftersound decay
     and beating depth for partials 1..N
  4. brightness over time: spectral centroid at several times
  5. attack and body: attack time, energy below the fundamental (hammer/key-bed thump)
  6. stereo image: inter-channel correlation and side/mid ratio

Usage: python3 -P tools/analysis/note_compare.py A.wav B.wav --midi 36 [--labels Pianoteq,Model]
"""
from __future__ import annotations

import argparse
import math
import os
import sys

import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from pianoanalysis.audio import find_onset  # noqa: E402
from pianoanalysis.partials import fit_inharmonicity, partial_envelope  # noqa: E402

BANDS = 1000.0 * 2.0 ** (np.arange(-15, 10) / 3.0)  # ~31 Hz ... 8 kHz


def load_stereo(path: str) -> tuple[np.ndarray, int]:
    fs, d = wavfile.read(path)
    x = d.astype(np.float64)
    if np.issubdtype(d.dtype, np.integer):
        x /= float(np.iinfo(d.dtype).max)
    if x.ndim == 1:
        x = np.stack([x, x], axis=1)
    onset = find_onset(x.mean(axis=1), fs)
    return x[onset:], fs


def db(v: float) -> float:
    return 10 * math.log10(max(v, 1e-30))


def band_levels(m: np.ndarray, fs: int, t0: float, t1: float) -> np.ndarray:
    seg = m[int(t0 * fs): int(t1 * fs)]
    spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
    f = np.fft.rfftfreq(len(seg), 1 / fs)
    return np.array([spec[(f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))].sum() for c in BANDS]) + 1e-30


def centroid(m: np.ndarray, fs: int, t: float, width: float = 0.2) -> float:
    seg = m[int(t * fs): int((t + width) * fs)]
    if len(seg) < 64:
        return float("nan")
    spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
    f = np.fft.rfftfreq(len(seg), 1 / fs)
    return float(np.sum(f * spec) / (np.sum(spec) + 1e-30))


def analyse(x: np.ndarray, fs: int, midi: int, partials: int) -> dict:
    m = x.mean(axis=1)
    nominal = 440 * 2 ** ((midi - 69) / 12)
    fit = fit_inharmonicity(m, fs, 0, nominal)
    out: dict = {"fs": fs, "f0": fit.f0, "B": fit.B}
    out["peak_db"] = 20 * math.log10(np.max(np.abs(x)) + 1e-12)
    rms = lambda a, b: db(np.mean(m[int(a * fs): int(b * fs)] ** 2))  # noqa: E731
    out["level"] = {w: rms(*w) for w in ((0.0, 0.2), (0.2, 1.0), (1.0, 3.0), (3.0, 6.0))}
    # Overall decay from 100 ms RMS frames.
    hop = int(0.1 * fs)
    frames = np.array([db(np.mean(m[i:i + hop] ** 2)) for i in range(0, len(m) - hop, hop)])
    t = np.arange(len(frames)) * 0.1
    def slope(a, b):
        sel = (t >= a) & (t <= b)
        return float(-np.polyfit(t[sel], frames[sel], 1)[0]) if sel.sum() > 3 else float("nan")
    out["decay"] = {"0.1-1.5 s": slope(0.1, 1.5), "2-7 s": slope(2.0, 7.0)}
    # Spectral balance.
    out["bands"] = {w: band_levels(m, fs, *w) for w in ((0.0, 0.3), (0.3, 1.5), (2.0, 6.0))}
    # Partials.
    rows = []
    for n in range(1, partials + 1):
        fn = n * fit.f0 * math.sqrt(1 + fit.B * n * n)
        if fn > 0.45 * fs or fn > 9000:
            break
        tt, env = partial_envelope(m, fs, fn)
        attack = float(env[(tt > 0.02) & (tt < 0.2)].max())
        def rate(a, b):
            sel = (tt >= a) & (tt <= b)
            return float(-np.polyfit(tt[sel], env[sel], 1)[0]) if sel.sum() > 8 else float("nan")
        # Beating depth: residual of a linear dB fit over 0.2-3 s (std, dB).
        sel = (tt >= 0.2) & (tt <= 3.0)
        resid = env[sel] - np.polyval(np.polyfit(tt[sel], env[sel], 1), tt[sel]) if sel.sum() > 8 else np.array([np.nan])
        measured = fit.freqs[n - 1] if n - 1 < len(fit.freqs) else float("nan")
        cents = 1200 * math.log2(measured / (n * nominal)) if np.isfinite(measured) else float("nan")
        rows.append({"n": n, "freq": fn, "cents_vs_harmonic": cents, "attack": attack,
                     "prompt": rate(0.05, 1.0), "after": rate(2.0, 6.0), "beat": float(np.std(resid))})
    top = max(r["attack"] for r in rows)
    for r in rows:
        r["attack_rel"] = r["attack"] - top
    out["partials"] = rows
    out["centroid"] = {tc: centroid(m, fs, tc) for tc in (0.02, 0.25, 0.5, 1.0, 2.0, 4.0)}
    # Attack time (10 % -> 90 % of the max of a 2 ms envelope) and sub-fundamental energy.
    env = np.sqrt(np.convolve(m ** 2, np.ones(int(0.002 * fs)) / int(0.002 * fs), mode="same"))
    pk = int(np.argmax(env[: int(0.2 * fs)]))
    i10 = int(np.argmax(env[:pk + 1] >= 0.1 * env[pk])); i90 = int(np.argmax(env[:pk + 1] >= 0.9 * env[pk]))
    out["attack_ms"] = (i90 - i10) / fs * 1e3
    seg = m[: int(0.3 * fs)]
    spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)), 1 << 15)) ** 2
    f = np.fft.rfftfreq(1 << 15, 1 / fs)
    out["below_f0_db"] = db(spec[(f > 20) & (f < 0.8 * fit.f0)].sum() / spec[f > 20].sum())
    # Stereo.
    l, r = x[: int(3 * fs), 0], x[: int(3 * fs), 1]
    out["corr"] = float(np.corrcoef(l, r)[0, 1])
    out["side_mid_db"] = db(np.mean((l - r) ** 2) / (np.mean((l + r) ** 2) + 1e-30))
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--midi", type=int, required=True)
    ap.add_argument("--labels", default="A,B")
    ap.add_argument("--partials", type=int, default=24)
    args = ap.parse_args()
    la, lb = args.labels.split(",")
    xa, fsa = load_stereo(args.a)
    xb, fsb = load_stereo(args.b)
    A, B = analyse(xa, fsa, args.midi, args.partials), analyse(xb, fsb, args.midi, args.partials)
    w = 9

    print(f"== Pitch and string stiffness ({la} | {lb})")
    print(f"   f0 {A['f0']:.3f} | {B['f0']:.3f} Hz   B {A['B']:.2e} | {B['B']:.2e}")
    print(f"\n== Level and envelope (dBFS, each file's own gain)")
    print(f"   peak {A['peak_db']:.1f} | {B['peak_db']:.1f}")
    for k in A["level"]:
        print(f"   RMS {k[0]:.1f}-{k[1]:.1f} s: {A['level'][k]:6.1f} | {B['level'][k]:6.1f}   "
              f"(relative to own 0-0.2 s: {A['level'][k]-A['level'][(0.0,0.2)]:+5.1f} | {B['level'][k]-B['level'][(0.0,0.2)]:+5.1f})")
    for k in A["decay"]:
        print(f"   overall decay {k}: {A['decay'][k]:5.1f} | {B['decay'][k]:5.1f} dB/s")

    print(f"\n== Spectral balance, 1/3-octave bands: {lb} minus {la} (dB, each normalised to its own total)")
    print("   Hz      " + "".join(f"{c:>{w}.0f}" for c in BANDS))
    for win in A["bands"]:
        a, b = A["bands"][win], B["bands"][win]
        d = 10 * np.log10(b / b.sum()) - 10 * np.log10(a / a.sum())
        print(f"   {win[0]:.1f}-{win[1]:.1f}s " + "".join(f"{v:>+{w}.1f}" for v in d))

    print(f"\n== Partials ({la} | {lb}): tuning re. harmonic n*f_nominal (cents), attack level re. strongest (dB),")
    print("   prompt decay 0.05-1 s and aftersound 2-6 s (dB/s), beating depth (dB std)")
    print("     n   cents            attack           prompt          after           beating")
    for ra, rb in zip(A["partials"], B["partials"]):
        def f(v, spec="{:6.1f}"):
            return "   —  " if not np.isfinite(v) else spec.format(v)
        print(f"   {ra['n']:3d}  {f(ra['cents_vs_harmonic'])} | {f(rb['cents_vs_harmonic'])}  "
              f"{f(ra['attack_rel'])} | {f(rb['attack_rel'])}  {f(ra['prompt'])} | {f(rb['prompt'])}  "
              f"{f(ra['after'])} | {f(rb['after'])}  {f(ra['beat'], '{:5.1f}')} | {f(rb['beat'], '{:5.1f}')}")

    print(f"\n== Brightness over time: spectral centroid (Hz)")
    for t in A["centroid"]:
        print(f"   t={t:4.2f} s: {A['centroid'][t]:7.0f} | {B['centroid'][t]:7.0f}")
    print(f"\n== Attack and body")
    print(f"   attack time 10-90 %: {A['attack_ms']:.1f} | {B['attack_ms']:.1f} ms")
    print(f"   energy below 0.8 f0 in the first 300 ms (thump/body): {A['below_f0_db']:.1f} | {B['below_f0_db']:.1f} dB re. total")
    print(f"\n== Stereo")
    print(f"   L/R correlation {A['corr']:.2f} | {B['corr']:.2f}   side/mid {A['side_mid_db']:.1f} | {B['side_mid_db']:.1f} dB")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

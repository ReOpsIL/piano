"""Inharmonic partial analysis.

A stiff string has partials at f_n = n f0 sqrt(1 + B n^2). We estimate (f0, B) by
a coarse grid search maximising the spectral energy at the predicted partial
positions, then refine with peak picking and a linear least-squares fit of
(f_n / n)^2 = f0^2 + f0^2 B n^2. Partial envelopes are obtained by heterodyning
each partial to DC and low-pass filtering, which is robust to beating.
"""
from __future__ import annotations

from dataclasses import dataclass, field

import numpy as np
from scipy.ndimage import median_filter
from scipy.signal import fftconvolve


@dataclass
class PartialFit:
    f0: float
    B: float
    freqs: np.ndarray            # measured partial frequencies (nan if not found)
    numbers: np.ndarray          # partial numbers n
    amps_db: np.ndarray = field(default_factory=lambda: np.zeros(0))  # attack amplitudes (dB re max)


def _spectrum(seg: np.ndarray, fs: int, zero_pad: int = 4) -> tuple[np.ndarray, np.ndarray]:
    win = np.hanning(len(seg))
    n_fft = 1 << int(np.ceil(np.log2(len(seg) * zero_pad)))
    spec = np.abs(np.fft.rfft(seg * win, n_fft))
    freqs = np.fft.rfftfreq(n_fft, 1.0 / fs)
    return freqs, spec


def fit_inharmonicity(x: np.ndarray, fs: int, onset: int, nominal_hz: float,
                      max_freq: float = 9000.0, max_partials: int = 60) -> PartialFit:
    """Estimates f0 and B of a note starting at `onset` with nominal pitch `nominal_hz`."""
    seg_len = int(min(len(x) - onset - int(0.03 * fs), max(0.6, 24.0 / nominal_hz) * fs * 2.0))
    seg = x[onset + int(0.03 * fs): onset + int(0.03 * fs) + seg_len]
    freqs, spec = _spectrum(seg, fs)
    df = freqs[1] - freqs[0]
    # Whitened log spectrum: prominence (dB) above a local median, clipped at 0. Noise bins then
    # contribute nothing, so candidates are not rewarded for predicting *fewer* partials.
    log_spec = 20 * np.log10(spec + 1e-12 * spec.max())
    width = max(9, int(1.5 * nominal_hz / df) | 1)
    prominence = np.clip(log_spec - median_filter(log_spec, size=width, mode="nearest"), 0, None)

    n_max = int(min(max_partials, max_freq / nominal_hz))
    n = np.arange(1, max(n_max, 1) + 1, dtype=float)

    def score(f0: float, B: float) -> float:
        fn = n * f0 * np.sqrt(1 + B * n * n)
        fn = fn[fn < min(max_freq, fs * 0.45)]
        idx = np.clip(np.round(fn / df).astype(int), 0, len(spec) - 1)
        return float(np.sum(prominence[idx]))

    best = (-np.inf, nominal_hz, 1e-4)
    for B in np.geomspace(1e-5, 6e-2, 48):
        for cents in np.arange(-110, 110.1, 1.0):
            # Search f0 such that partial 1 = nominal * cents.
            f1 = nominal_hz * 2 ** (cents / 1200)
            f0 = f1 / np.sqrt(1 + B)
            s = score(f0, B)
            if s > best[0]:
                best = (s, f0, B)
    _, f0, B = best

    # Refinement: pick the local maximum near each predicted partial, then least squares.
    measured = np.full(len(n), np.nan)
    for i, k in enumerate(n):
        pred = k * f0 * np.sqrt(1 + B * k * k)
        if pred >= min(max_freq, fs * 0.45):
            break
        half = max(2.0 * df, 0.25 * f0 * 0.15)
        lo, hi = int((pred - half) / df), int((pred + half) / df) + 1
        if hi <= lo + 2:
            continue
        j = lo + int(np.argmax(spec[lo:hi]))
        # Require a real peak (well above the local median).
        if spec[j] > 6 * np.median(spec[max(0, lo - 50):hi + 50]):
            # Parabolic interpolation on log magnitude.
            a, b, c = np.log(spec[j - 1: j + 2] + 1e-12)
            p = 0.5 * (a - c) / (a - 2 * b + c) if (a - 2 * b + c) != 0 else 0.0
            measured[i] = (j + p) * df
    ok = ~np.isnan(measured)
    if ok.sum() >= 4:
        y = (measured[ok] / n[ok]) ** 2
        A = np.vstack([np.ones(ok.sum()), n[ok] ** 2]).T
        coef, *_ = np.linalg.lstsq(A, y, rcond=None)
        if coef[0] > 0 and coef[1] > 0:
            f0 = float(np.sqrt(coef[0]))
            B = float(coef[1] / coef[0])
    return PartialFit(f0=float(f0), B=float(B), freqs=measured, numbers=n)


def partial_envelope(x: np.ndarray, fs: int, freq: float, hop_s: float = 0.01,
                     smooth_s: float | None = None) -> tuple[np.ndarray, np.ndarray]:
    """Amplitude envelope (dB) of the component at `freq` via heterodyning + moving average."""
    if smooth_s is None:
        smooth_s = max(0.02, 6.0 / freq)
    t = np.arange(len(x)) / fs
    base = x * np.exp(-2j * np.pi * freq * t)
    win = int(smooth_s * fs)
    kernel = np.hanning(win)
    kernel /= kernel.sum()
    hop = int(hop_s * fs)
    lp = fftconvolve(base, kernel, mode="same")[::hop]
    env_db = 20 * np.log10(2 * np.abs(lp) + 1e-12)
    return np.arange(len(lp)) * hop_s, env_db


def decay_rates(times: np.ndarray, env_db: np.ndarray, noise_db: float,
                early: tuple[float, float], late: tuple[float, float]) -> tuple[float, float]:
    """Linear-regression decay slopes (dB/s, positive = decaying) in two time windows.

    Samples within 10 dB of the noise floor are ignored. Returns nan if a window
    has too little usable data.
    """
    out = []
    for a, b in (early, late):
        m = (times >= a) & (times <= b) & (env_db > noise_db + 10)
        if m.sum() < 8:
            out.append(float("nan"))
            continue
        slope = np.polyfit(times[m], env_db[m], 1)[0]
        out.append(float(-slope))
    return out[0], out[1]

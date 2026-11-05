"""Note-level features for model/reference comparison."""
from __future__ import annotations

from dataclasses import dataclass, asdict

import numpy as np

from .audio import find_onset, load_mono
from .partials import decay_rates, fit_inharmonicity, partial_envelope

PARTIALS_FOR_DECAY = (1, 2, 3, 4, 6, 8, 12)


@dataclass
class NoteFeatures:
    path: str
    midi: int
    f0: float
    B: float
    stretch_cents: float              # partial 1 vs equal temperament (A4 = 440)
    attack_db: list[float]            # partial amplitudes 50-150 ms after onset, dB re strongest
    attack_slope_db_per_oct: float    # spectral tilt of the attack partials
    centroid_hz: float                # spectral centroid of the first 300 ms
    decay_early: dict[int, float]     # dB/s per partial, early window
    decay_late: dict[int, float]      # dB/s per partial, late window
    rms_db: float                     # level of the first 500 ms
    ringing_db: float = 0.0           # energy *between* the partials, 0.3-1.0 s (metallic/spring ringing)
    attack_noise_db: float = 0.0      # non-partial energy in the first 40 ms (hammer/key-bed thunk)
    tail_centroid_hz: float = 0.0     # brightness of the sustain, 0.6-1.2 s

    def to_dict(self) -> dict:
        return asdict(self)


def _windows(f0: float) -> tuple[tuple[float, float], tuple[float, float]]:
    """Early (prompt sound) and late (aftersound) fit windows, longer for bass notes."""
    if f0 < 150:
        return (0.1, 1.5), (3.0, 8.0)
    if f0 < 600:
        return (0.08, 1.0), (2.0, 6.0)
    return (0.05, 0.5), (1.0, 3.0)


def analyze_note(path: str, midi: int, max_seconds: float = 12.0) -> NoteFeatures:
    x, fs = load_mono(path)
    onset = find_onset(x, fs)
    x = x[onset: onset + int(max_seconds * fs)]
    nominal = 440.0 * 2 ** ((midi - 69) / 12)
    fit = fit_inharmonicity(x, fs, 0, nominal)

    # Noise floor: quietest 5% of 50 ms frames over the last part of the file.
    frame = int(0.05 * fs)
    frames = x[: len(x) // frame * frame].reshape(-1, frame)
    frame_db = 10 * np.log10(np.mean(frames ** 2, axis=1) + 1e-20)
    noise_db = float(np.percentile(frame_db, 5))

    early, late = _windows(fit.f0)
    attack, decay_e, decay_l = [], {}, {}
    numbers = np.arange(1, 25)
    for k in numbers:
        fk = k * fit.f0 * np.sqrt(1 + fit.B * k * k)
        if fk > min(9000.0, 0.45 * fs):
            break
        t, env = partial_envelope(x, fs, fk)
        m = (t >= 0.05) & (t <= 0.15)
        attack.append(float(np.max(env[m])) if m.any() else -120.0)
        if k in PARTIALS_FOR_DECAY:
            # Envelope noise floor per partial: narrowband, so subtract bandwidth gain roughly.
            e, l = decay_rates(t, env, np.percentile(env, 5), early, late)
            decay_e[int(k)], decay_l[int(k)] = e, l
    attack_arr = np.array(attack)
    attack_rel = attack_arr - attack_arr.max() if len(attack_arr) else attack_arr
    if len(attack_rel) >= 3:
        octs = np.log2(np.arange(1, len(attack_rel) + 1))
        slope = float(np.polyfit(octs, attack_rel, 1)[0])
    else:
        slope = float("nan")

    seg = x[: int(0.3 * fs)]
    spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
    freqs = np.fft.rfftfreq(len(seg), 1 / fs)
    centroid = float(np.sum(freqs * spec) / np.sum(spec))
    rms = 10 * np.log10(np.mean(x[: int(0.5 * fs)] ** 2) + 1e-20)

    def residual_db(t0: float, t1: float) -> float:
        """Energy outside narrow bands around the partials, relative to the total (dB)."""
        seg = x[int(t0 * fs): int(t1 * fs)]
        if len(seg) < 256:
            return float("nan")
        spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg)))) ** 2
        freqs = np.fft.rfftfreq(len(seg), 1 / fs)
        band = (freqs > 40) & (freqs < 8000)
        mask = np.zeros_like(freqs, dtype=bool)
        half = max(6.0, 3.0 * fs / len(seg))  # unison spread + window main lobe
        for k in range(1, 200):
            fk = k * fit.f0 * np.sqrt(1 + fit.B * k * k)
            if fk > 8000:
                break
            mask |= np.abs(freqs - fk) < half
        total = spec[band].sum() + 1e-30
        return float(10 * np.log10(spec[band & ~mask].sum() / total + 1e-12))

    ringing = residual_db(0.3, 1.0)
    attack_noise = residual_db(0.0, 0.04)
    tail = x[int(0.6 * fs): int(1.2 * fs)]
    tspec = np.abs(np.fft.rfft(tail * np.hanning(len(tail))))
    tfreqs = np.fft.rfftfreq(len(tail), 1 / fs)
    tail_centroid = float(np.sum(tfreqs * tspec) / (np.sum(tspec) + 1e-30))

    stretch = 1200 * np.log2(fit.f0 * np.sqrt(1 + fit.B) / nominal)
    return NoteFeatures(path=path, midi=midi, f0=fit.f0, B=fit.B, stretch_cents=float(stretch),
                        attack_db=[round(v, 1) for v in attack_rel.tolist()],
                        attack_slope_db_per_oct=slope, centroid_hz=centroid,
                        decay_early=decay_e, decay_late=decay_l, rms_db=float(rms),
                        ringing_db=ringing, attack_noise_db=attack_noise, tail_centroid_hz=tail_centroid)

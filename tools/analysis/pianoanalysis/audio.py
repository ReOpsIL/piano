"""WAV loading and onset detection."""
from __future__ import annotations

import numpy as np
from scipy.io import wavfile


def load_mono(path: str) -> tuple[np.ndarray, int]:
    """Loads a WAV file (int16/int24/int32/float) as a mono float64 signal in [-1, 1]."""
    fs, data = wavfile.read(path)
    x = data.astype(np.float64)
    if np.issubdtype(data.dtype, np.integer):
        x /= float(np.iinfo(data.dtype).max)
    if x.ndim == 2:
        x = x.mean(axis=1)
    return x, int(fs)


def load_channels(path: str) -> tuple[np.ndarray, int]:
    """Loads a WAV file as an array of shape (frames, channels), floats in [-1, 1].

    Use this for level and brightness. A mono sum cancels whatever differs between the channels, so
    it reads a properly diffuse treble as about 3 dB quieter than it is, while two ears hear both.
    """
    fs, data = wavfile.read(path)
    x = data.astype(np.float64)
    if np.issubdtype(data.dtype, np.integer):
        x /= float(np.iinfo(data.dtype).max)
    return (x.reshape(-1, 1) if x.ndim == 1 else x), int(fs)


def find_onset(x: np.ndarray, fs: int, threshold: float = 0.1) -> int:
    """Index of the first sample whose magnitude exceeds `threshold` x peak, minus 2 ms."""
    peak = np.max(np.abs(x))
    if peak <= 0:
        return 0
    idx = int(np.argmax(np.abs(x) > threshold * peak))
    return max(0, idx - int(0.002 * fs))

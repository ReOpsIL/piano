#!/usr/bin/env python3
"""Render the showcase demo: an original piece for synths, particles and piano.

Every part is played by hk_render on a factory patch, with no audio from anywhere else, and the
parts are mixed here. The piece is in D minor at 96 bpm, and ends in D major.

  Stars    particle clouds in a slow chord cycle, in the Space scene
  Motion   a glass arpeggio, a warm pad and a sub bass come in
  Song     a lead sings over a new chord cycle
  Peak     stabs, choir, sparkle and the melody an octave up
  Alone    everything falls away to a felt piano and a cloud
  Home     a last chord in the major, dissolving

Usage: python3 -P tools/analysis/make_synth_demo.py OUT.wav [--keep STEM_DIR]
"""
from __future__ import annotations

import argparse
import concurrent.futures
import os
import random
import subprocess
import sys
import tempfile

import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
from make_demo import release_before_restrike  # noqa: E402
from pianoanalysis.audio import load_channels  # noqa: E402

RENDER = os.path.join(ROOT, "build", "engine", "hk_render")
FS = 48000
BPM = 96.0
BEAT = 60.0 / BPM
BAR = 4 * BEAT
TAIL = 10.0

CHORDS = {
    "Dm": [50, 57, 62, 65], "Bb": [46, 53, 62, 65], "F": [53, 60, 65, 69], "C": [48, 55, 64, 67],
    "Gm": [43, 58, 62, 67], "A": [45, 57, 61, 64], "D": [50, 57, 62, 66],
}
ROOTS = {"Dm": 38, "Bb": 34, "F": 41, "C": 36, "Gm": 31, "A": 33, "D": 38}
STARS = ["Dm", "Dm", "Bb", "Bb", "F", "F", "C", "C"]
SONG = ["Gm", "Bb", "Dm", "C", "Gm", "Bb", "A", "A"]

# (beats, note name) per bar, over SONG.
TUNE = [
    [(2, "D5"), (1, "Bb4"), (1, "C5")], [(1.5, "F5"), (.5, "D5"), (1, "C5"), (1, "Bb4")],
    [(3, "A4"), (1, "D5")], [(1.5, "E5"), (.5, "D5"), (2, "C5")],
    [(2, "D5"), (1, "G5"), (1, "F5")], [(3, "D5"), (1, "F5")],
    [(2, "E5"), (1, "C#5"), (1, "A4")], [(4, "A4")],
]
# The same idea, higher, over STARS.
PEAK_TUNE = [
    [(2, "A5"), (1, "F5"), (1, "D5")], [(1, "E5"), (1, "F5"), (2, "A5")],
    [(2, "Bb5"), (1, "F5"), (1, "D5")], [(3, "F5"), (1, "G5")],
    [(2, "A5"), (1, "C6"), (1, "A5")], [(3, "A5"), (1, "G5")],
    [(2, "G5"), (1, "E5"), (1, "C5")], [(4, "E5")],
]

STARS_AT, MOTION_AT, SONG_AT, PEAK_AT, ALONE_AT, HOME_AT, END_AT = 0, 8, 16, 24, 32, 40, 44
SEMITONES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
Note = tuple[float, int, float, float]


def midi(name: str) -> int:
    pitch, octave = name[:-1], int(name[-1])
    return 12 * (octave + 1) + SEMITONES[pitch[0]] + {"": 0, "#": 1, "b": -1}[pitch[1:]]


def at(bar: float, beat: float = 0.0) -> float:
    return bar * BAR + beat * BEAT


def chords(cycle: list[str], first: int, bars: int, velocity: float, shift: int = 0) -> list[Note]:
    """Each chord held to the next. The last bar of a cycle lets go a little early, so it breathes."""
    notes = []
    for bar in range(bars):
        name = cycle[bar % len(cycle)]
        if bar > 0 and cycle[(bar - 1) % len(cycle)] == name:
            continue
        span = 1
        while bar + span < bars and cycle[(bar + span) % len(cycle)] == name:
            span += 1
        notes += [(at(first + bar), n + shift, velocity, span * BAR - 0.08) for n in CHORDS[name]]
    return notes


def tune(lines: list[list[tuple[float, str]]], first: int, velocity: float, shift: int = 0,
         legato: float = 0.92, seed: int = 1) -> list[Note]:
    human = random.Random(seed)
    notes = []
    for bar, line in enumerate(lines):
        beat = 0.0
        for length, name in line:
            accent = 0.08 if beat == 0 else 0.0
            notes.append((at(first + bar, beat) + human.uniform(-0.006, 0.006), midi(name) + shift,
                          velocity + accent + human.uniform(-0.03, 0.03), length * BEAT * legato))
            beat += length
    return notes


def eighths(cycle: list[str], first: int, bars: int, velocity: float) -> list[Note]:
    pattern = [0, 0, 12, 0, 0, 12, 0, 7]
    notes = []
    for bar in range(bars):
        root = ROOTS[cycle[bar % len(cycle)]]
        for step, offset in enumerate(pattern):
            lift = 0.08 if step % 4 == 0 else 0.0
            notes.append((at(first + bar, step / 2), root + offset, velocity + lift, BEAT * 0.42))
    return notes


def roots(cycle: list[str], first: int, bars: int, velocity: float) -> list[Note]:
    return [(at(first + bar), ROOTS[cycle[bar % len(cycle)]], velocity, BAR - 0.1) for bar in range(bars)]


def stabs(cycle: list[str], first: int, bars: int, velocity: float) -> list[Note]:
    rhythm = [0.0, 1.5, 3.0]
    notes = []
    for bar in range(bars):
        for beat in rhythm:
            notes += [(at(first + bar, beat), n + 12, velocity, BEAT * 0.5) for n in CHORDS[cycle[bar % len(cycle)]]]
    return notes


def hits(first: int, bars: int, every: int, note: int, velocity: float) -> list[Note]:
    return [(at(first + bar), note, velocity, BAR * 1.5) for bar in range(0, bars, every)]


def piano_hand(first: int) -> list[Note]:
    notes = []
    for bar, name in enumerate(SONG):
        root = CHORDS[name][0]
        notes += [(at(first + bar), root - 12 if root > 45 else root, 0.42, BAR * 0.96),
                  (at(first + bar, 2), root + 7, 0.34, BAR * 0.46)]
    return notes


def stems() -> list[dict]:
    """Each part: its patch, its notes, how loud it sits, and the bars where it fades in and out."""
    last = END_AT
    return [
        dict(name="stars", patch="Slow Glass Rise", notes=chords(STARS, STARS_AT, 8, 0.6) + chords(STARS, MOTION_AT, 8, 0.55),
             gain=0.3, span=(0, MOTION_AT + 8), params=["ambience_scene=29", "ambience_level=0.5", "ambience_swell=0.3"]),
        dict(name="moon", patch="Moon Glass", notes=chords(STARS, STARS_AT, 8, 0.5, 12), gain=0.5, span=(0, 10)),
        dict(name="arp", patch="Crystal Arp", notes=chords(STARS, MOTION_AT, 8, 0.6, 12) + chords(SONG, SONG_AT, 8, 0.6, 12),
             gain=1.0, span=(MOTION_AT, PEAK_AT)),
        dict(name="pad", patch="Warm Pad", notes=chords(STARS, MOTION_AT, 8, 0.55) + chords(SONG, SONG_AT, 8, 0.6) + chords(STARS, PEAK_AT, 8, 0.7),
             gain=0.7, span=(MOTION_AT, ALONE_AT + 1)),
        dict(name="sub", patch="Soft Sub", notes=roots(STARS, MOTION_AT, 8, 0.6) + eighths(SONG, SONG_AT, 8, 0.6) + eighths(STARS, PEAK_AT, 8, 0.7),
             gain=0.85, span=(MOTION_AT, ALONE_AT)),
        dict(name="lead", patch="Unison Lead", notes=tune(TUNE, SONG_AT, 0.66) + tune(PEAK_TUNE, PEAK_AT, 0.72), gain=2.0, span=(SONG_AT, ALONE_AT)),
        dict(name="ping", patch="Ping Pong Arp", notes=chords(SONG, SONG_AT, 8, 0.5, 12) + chords(STARS, PEAK_AT, 8, 0.6, 12),
             gain=0.8, span=(SONG_AT, ALONE_AT)),
        dict(name="stabs", patch="Power Stabs", notes=stabs(STARS, PEAK_AT, 8, 0.7), gain=1.1, span=(PEAK_AT, ALONE_AT)),
        dict(name="choir", patch="Hall Choir", notes=chords(STARS, PEAK_AT, 8, 0.65, 12), gain=0.6, span=(PEAK_AT, ALONE_AT + 1)),
        dict(name="prism", patch="Prism", notes=chords(STARS, PEAK_AT, 8, 0.6, 12), gain=0.9, span=(PEAK_AT, ALONE_AT + 2)),
        dict(name="comet", patch="Comet Tail", notes=hits(PEAK_AT, 8, 2, 74, 0.8), gain=2.0, span=(PEAK_AT, ALONE_AT + 2)),
        dict(name="piano", patch="Midnight Felt", notes=tune(TUNE, ALONE_AT, 0.5, -12, 1.0, seed=2) + piano_hand(ALONE_AT) +
             [(at(HOME_AT) + 0.04 * i, n, 0.46, 6.0) for i, n in enumerate(CHORDS["D"])], gain=1.0, span=(ALONE_AT, last + 3)),
        dict(name="mist", patch="Bell Mist", notes=chords(SONG, ALONE_AT, 8, 0.5, 12), gain=0.5, span=(ALONE_AT, HOME_AT + 1)),
        dict(name="home", patch="Aurora", notes=[(at(HOME_AT), n, 0.6, 3 * BAR) for n in CHORDS["D"]] +
             [(at(HOME_AT), n + 12, 0.5, 3 * BAR) for n in CHORDS["D"]], gain=0.4, span=(HOME_AT, last + 3)),
    ]


def render(stem: dict, directory: str, bpm: float = BPM) -> tuple[dict, np.ndarray]:
    path = os.path.join(directory, stem["name"] + ".wav")
    notes = release_before_restrike(stem["notes"])
    seq = ",".join(f"{t:.3f}:{n}:{min(v, 1.0):.3f}:{d:.3f}" for t, n, v, d in notes)
    command = [RENDER, "--out", path, "--sr", str(FS), "--preset", stem["patch"], "--seq", seq, "--tail", str(TAIL + 20),
               "--param", f"tempo={bpm:g}"]
    for param in stem.get("params", []):
        command += ["--param", param]
    subprocess.run(command, check=True, capture_output=True, text=True)
    audio, _ = load_channels(path)
    return stem, np.asarray(audio, dtype=float)


def envelope(span: tuple[float, float], length: int, bar: float) -> np.ndarray:
    """One bar in, two bars out, so parts arrive and leave without an edge."""
    start, end = span[0] * bar, span[1] * bar
    times = np.arange(length) / FS
    rise = np.clip((times - start + 0.02) / max(0.02, bar if start > 0 else 0.02), 0.0, 1.0)
    fall = np.clip((end + 2 * bar - times) / (2 * bar), 0.0, 1.0)
    return np.sin(0.5 * np.pi * rise) * np.sin(0.5 * np.pi * fall)


def build(parts: list[dict], seconds: float, out: str, directory: str, bpm: float, bar: float,
          loudness_db: float = -20.0) -> None:
    """Renders every part, mixes them and writes `out`. `seconds` includes the final fade."""
    os.makedirs(directory, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(6) as pool:
        rendered = list(pool.map(lambda s: render(s, directory, bpm), parts))
    length = int(seconds * FS)
    mix = np.zeros((length, 2))
    for stem, audio in rendered:
        audio = audio.reshape(-1, 2) if audio.ndim == 2 and audio.shape[1] == 2 else audio.T.reshape(-1, 2)
        audio = audio[:length]
        shaped = audio * envelope(stem["span"], len(audio), bar)[:, None] * stem["gain"]
        mix[: len(shaped)] += shaped
        active = audio[int(stem["span"][0] * bar * FS): int(min(stem["span"][1] * bar, seconds) * FS)]
        print(f"  {stem['name']:7} {stem['patch']:18} {20 * np.log10(np.sqrt(np.mean(active ** 2)) + 1e-12) + 20 * np.log10(stem['gain']):6.1f} dB")
    fade = np.clip((seconds - np.arange(length) / FS) / 6.0, 0.0, 1.0)
    mix *= fade[:, None]
    # Set the loudness, keeping the peaks clear, then round the loudest rather than clip them.
    rms = np.sqrt(np.mean(mix ** 2))
    mix *= min(10 ** (loudness_db / 20) / rms, 10 ** (-3.0 / 20) / np.max(np.abs(mix)))
    mix = np.tanh(1.25 * mix) / 1.25
    wavfile.write(out, FS, mix.astype(np.float32))
    print(f"{out}: {seconds:.0f} s, peak {20 * np.log10(np.max(np.abs(mix))):.1f} dBFS, rms {20 * np.log10(np.sqrt(np.mean(mix ** 2))):.1f} dB")


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("out")
    ap.add_argument("--keep", help="keep the rendered parts in this folder")
    a = ap.parse_args()
    build(stems(), at(END_AT) + TAIL, a.out, a.keep or tempfile.mkdtemp(), BPM, BAR)


if __name__ == "__main__":
    main()

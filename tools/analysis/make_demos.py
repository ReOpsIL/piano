#!/usr/bin/env python3
"""Render the app's other demos: original pieces that show off different corners of the instrument.

Each is played by hk_render on factory patches and mixed by make_synth_demo.build(). The Cathedral
opens with the first bars of Bach's Toccata in D minor, BWV 565, which is public domain. All the
rest is written here.

Usage: python3 -P tools/analysis/make_demos.py OUT_DIR [--only "Neon Drive"] [--keep STEM_DIR]
"""
from __future__ import annotations

import argparse
import os
import random
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from make_synth_demo import build, midi  # noqa: E402

Note = tuple[float, int, float, float]


class Clock:
    """Bars and beats to seconds, plus the patterns every piece uses."""

    def __init__(self, bpm: float, beats: int = 4, swing: float = 0.0, seed: int = 1) -> None:
        self.bpm, self.beats, self.swing = bpm, beats, swing
        self.beat = 60.0 / bpm
        self.bar = beats * self.beat
        self.human = random.Random(seed)

    def at(self, bar: float, beat: float = 0.0) -> float:
        # Swing delays the off-beat eighth.
        if self.swing and abs(beat % 1 - 0.5) < 1e-6:
            beat += self.swing
        return bar * self.bar + beat * self.beat

    def chords(self, voicings: dict, cycle: list[str], first: int, bars: int, velocity: float, shift: int = 0) -> list[Note]:
        notes = []
        for bar in range(bars):
            name = cycle[bar % len(cycle)]
            if bar > 0 and cycle[(bar - 1) % len(cycle)] == name:
                continue
            span = 1
            while bar + span < bars and cycle[(bar + span) % len(cycle)] == name:
                span += 1
            notes += [(self.at(first + bar), n + shift, velocity, span * self.bar - 0.06) for n in voicings[name]]
        return notes

    def line(self, bars: list, first: int, velocity: float, shift: int = 0, legato: float = 0.92) -> list[Note]:
        notes = []
        for index, line in enumerate(bars):
            beat = 0.0
            for length, name in line:
                if name:
                    accent = 0.07 if beat == 0 else 0.0
                    notes.append((self.at(first + index, beat) + self.human.uniform(-0.006, 0.006), midi(name) + shift,
                                  velocity + accent + self.human.uniform(-0.03, 0.03), length * self.beat * legato))
                beat += length
        return notes

    def pulse(self, first: int, bars: int, beats: list[float], note: int, velocity: float, length: float) -> list[Note]:
        return [(self.at(first + bar, beat) + self.human.uniform(-0.003, 0.003), note,
                 velocity + self.human.uniform(-0.05, 0.05), length) for bar in range(bars) for beat in beats]


# The engine has no drums, so a hi-hat is the synth's noise through a high-pass filter.
HAT = ("synth_noise=1", "synth_sub=0", "synth_osc2_mix=0", "synth_filter_type=3", "synth_cutoff=7000", "synth_resonance=0.2",
       "synth_attack=0.001", "synth_decay=0.05", "synth_sustain=0", "synth_release=0.04", "reverb_mix=0.08", "volume=8")


def part(name: str, patch: str, notes: list[Note], gain: float, span: tuple[float, float], *params: str) -> dict:
    return dict(name=name, patch=patch, notes=notes, gain=gain, span=span, params=list(params))


# ---- Neon Drive: a night drive in synthwave ------------------------------------------------------

def neon_drive(tail: float = 8.0):
    c = Clock(112)
    chords = {"Am": [57, 60, 64, 69], "F": [53, 60, 65, 69], "C": [55, 60, 64, 67], "G": [55, 59, 62, 67]}
    roots = {"Am": 33, "F": 29, "C": 36, "G": 31}
    cycle = ["Am", "F", "C", "G"]
    tune = [
        [(1.5, "E5"), (.5, "D5"), (1, "C5"), (1, "B4")], [(1.5, "C5"), (.5, "A4"), (2, "A4")],
        [(1, "G4"), (1, "C5"), (1, "E5"), (1, "G5")], [(3, "D5"), (1, "B4")],
        [(1.5, "E5"), (.5, "G5"), (2, "A5")], [(1, "A5"), (1, "G5"), (1, "F5"), (1, "C5")],
        [(1.5, "E5"), (.5, "G5"), (2, "C6")], [(1, "B5"), (1, "A5"), (2, "G5")],
    ]
    bass = []
    for bar in range(4, 28):
        root = roots[cycle[bar % 4]]
        bass += c.pulse(bar, 1, [i / 2 for i in range(8)], root, 0.66, c.beat * 0.4)
    return c, [
        part("arp", "Running Eighths", c.chords(chords, cycle, 0, 28, 0.6), 0.8, (0, 28)),
        part("pad", "Eighties Strings", c.chords(chords, cycle, 4, 24, 0.55), 0.6, (4, 28)),
        part("kick", "Sub Bass", c.pulse(4, 24, [0, 1, 2, 3], 33, 0.9, 0.16), 1.0, (4, 28)),
        part("hats", "Sub Bass", c.pulse(4, 24, [.5, 1.5, 2.5, 3.5], 60, 0.75, 0.05), 3.5, (4, 28), *HAT),
        part("bass", "Rubber Bass", bass, 0.7, (4, 28)),
        part("lead", "Unison Lead", c.line(tune, 12, 0.68) + c.line(tune, 20, 0.74, 12), 1.5, (12, 28)),
        part("stabs", "Power Stabs", c.chords(chords, cycle, 20, 8, 0.65, 12), 0.6, (20, 28)),
        part("tines", "Tine Eighties", c.chords(chords, cycle, 12, 16, 0.5, 12), 1.2, (12, 28)),
        part("comet", "Comet Tail", c.pulse(12, 16, [0], 76, 0.8, 2.0)[::8], 2.5, (12, 30)),
        part("end", "Aurora", [(c.at(28), n, 0.6, c.bar * 3) for n in chords["Am"]], 0.6, (28, 32)),
    ], c.at(32) + tail


# ---- Cathedral: pipes, choir and a far bell ------------------------------------------------------

def cathedral(tail: float = 10.0):
    c = Clock(60)
    def gesture(start: float, shift: int, ending: list[str]) -> list[Note]:
        notes, t = [], start
        for name, length in [("A5", .09), ("G5", .09), ("A5", 1.3)]:
            notes.append((t, midi(name) + shift, 0.8, length))
            t += length
        t += 0.45
        for name in ending[:-1]:
            notes.append((t, midi(name) + shift, 0.8, 0.14))
            t += 0.14
        notes.append((t, midi(ending[-1]) + shift, 0.85, 1.5))
        return notes
    opening = gesture(0.4, 0, ["G5", "F5", "E5", "D5", "C#5", "D5"])
    opening += gesture(4.6, -12, ["E5", "F5", "C#5", "D5"])
    opening += gesture(8.6, -24, ["G5", "F5", "E5", "D5", "C#5", "D5"])
    rise = [midi(n) for n in "C#3 E3 G3 Bb3 C#4 E4 G4".split()]
    opening += [(13.0 + 0.15 * i, n, 0.8, 3.4 - 0.15 * i) for i, n in enumerate(rise)]
    opening += [(13.0, midi("D2"), 0.85, 3.4)]
    resolve = [midi(n) for n in "D2 D3 F#3 A3 D4 F#4 A4".split()]
    opening += [(16.6 + 0.03 * i, n, 0.85, 3.0) for i, n in enumerate(resolve)]

    voicings = {"Dm": [50, 57, 62, 65, 69], "Gm": [50, 58, 62, 67, 70], "A": [49, 57, 64, 69, 73], "Bb": [46, 53, 62, 65, 70],
                "F": [48, 57, 60, 65, 69], "C": [48, 55, 64, 67, 72], "D": [50, 57, 62, 66, 69]}
    roots = {"Dm": 38, "Gm": 31, "A": 33, "Bb": 34, "F": 41, "C": 36, "D": 38}
    cycle = ["Dm", "Gm", "A", "Dm", "Bb", "F", "C", "A", "Dm", "Gm", "A", "D"]
    first = 5  # bars at 60 bpm: the opening takes 20 seconds
    bass = [(c.at(first + i), roots[n], 0.85, c.bar - 0.1) for i, n in enumerate(cycle)]
    tune = [
        [(2, "A5"), (2, "D6")], [(3, "Bb5"), (1, "A5")], [(2, "C#6"), (2, "E6")], [(4, "D6")],
        [(2, "D6"), (2, "F6")], [(3, "C6"), (1, "A5")], [(2, "G5"), (2, "C6")], [(4, "C#6")],
        [(2, "D6"), (2, "A5")], [(2, "Bb5"), (2, "G5")], [(3, "A5"), (1, "C#6")], [(4, "D6")],
    ]
    bells = [(c.at(first + bar), 62, 0.7, 3.0) for bar in (0, 4, 8)] + [(c.at(first + 11), n, 0.7, 4.0) for n in (62, 69)]
    return c, [
        part("toccata", "Full Pipe", opening, 1.0, (0, first + 1)),
        part("organ", "Plenum", c.chords(voicings, cycle, first, 12, 0.7), 0.9, (first - 1, first + 13)),
        part("pedal", "Pedal Sixteen", bass, 1.6, (first - 1, first + 13)),
        part("choir", "Hall Choir", c.chords(voicings, cycle, first, 12, 0.65, 12), 0.5, (first, first + 13), "ambience_scene=23", "ambience_level=0.45"),
        part("solo", "Cathedral Reeds", c.line(tune, first, 0.7), 2.5, (first + 4, first + 13)),
        part("bells", "Church Bells", bells, 3.0, (first, first + 14)),
    ], c.at(first + 12) + tail


# ---- Paris Night: a waltz by the river -----------------------------------------------------------

def paris_night(tail: float = 6.0):
    c = Clock(132, beats=3)
    chords = {"Dm": [57, 62, 65], "Gm": [55, 62, 67], "A": [57, 61, 64], "F": [57, 60, 65], "C7": [55, 58, 64]}
    roots = {"Dm": 38, "Gm": 43, "A": 45, "F": 41, "C7": 36}
    form = ["Dm", "Dm", "Gm", "Gm", "A", "A", "Dm", "Dm", "F", "F", "C7", "C7", "F", "A", "Dm", "Dm"]
    tune = [
        [(1, "A4"), (1, "D5"), (1, "F5")], [(2, "E5"), (1, "D5")], [(1, "Bb4"), (1, "D5"), (1, "G5")], [(2, "F5"), (1, "E5")],
        [(1, "C#5"), (1, "E5"), (1, "A5")], [(2, "G5"), (1, "F5")], [(1, "F5"), (1, "E5"), (1, "D5")], [(3, "D5")],
        [(1, "C5"), (1, "F5"), (1, "A5")], [(2, "G5"), (1, "F5")], [(1, "E5"), (1, "G5"), (1, "Bb5")], [(2, "A5"), (1, "G5")],
        [(1, "A5"), (1, "G5"), (1, "F5")], [(1, "E5"), (1, "D5"), (1, "C#5")], [(2, "D5"), (1, "A4")], [(3, "D5")],
    ]
    bass, comp = [], []
    for bar in range(40):
        name = form[bar % 16]
        bass.append((c.at(bar + 4), roots[name], 0.75, c.beat * 0.8))
        for beat in (1, 2):
            comp += [(c.at(bar + 4, beat), n, 0.55, c.beat * 0.6) for n in chords[name]]
    intro_bass = c.pulse(0, 4, [0], 38, 0.7, c.beat * 0.8)
    intro_comp = [(c.at(bar, beat), n, 0.5, c.beat * 0.6) for bar in range(4) for beat in (1, 2) for n in chords["Dm"]]
    last = [(c.at(44), n, 0.65, c.bar * 2) for n in [50, 57, 62, 65, 69, 74]]
    return c, [
        part("cafe", "French Musette", c.line(tune, 4, 0.66, legato=0.97) + c.line(tune, 20, 0.72, legato=0.97) + c.line(tune[8:], 36, 0.68, legato=0.97) + last, 1.2, (0, 46), "ambience_scene=13", "ambience_level=0.22", "ambience_distance=0.3"),
        part("bass", "Finger Bass", intro_bass + bass, 0.8, (0, 45)),
        part("comp", "Accordion Reeds", intro_comp + comp, 1.2, (0, 44)),
        part("nylon", "Strummed Nylon", comp, 0.4, (8, 44)),
        part("harp", "Music Box", c.line(tune[:8], 20, 0.45, 12), 0.9, (20, 30)),
    ], c.at(46) + tail


# ---- Blue Hour: a small band after midnight ------------------------------------------------------

def blue_hour(tail: float = 6.0):
    c = Clock(108, swing=0.16)
    voicings = {"Dm7": [53, 57, 60, 64], "G7": [53, 59, 62, 64], "Cmaj7": [52, 55, 59, 62], "A7": [55, 61, 64, 66]}
    walk = {"Dm7": [38, 41, 45, 48], "G7": [43, 47, 50, 49], "Cmaj7": [36, 40, 43, 47], "A7": [45, 43, 40, 37]}
    cycle = ["Dm7", "G7", "Cmaj7", "A7"]
    head = [
        [(.5, "F5"), (.5, "E5"), (.5, "D5"), (.5, "C5"), (2, "A4")], [(1, "B4"), (.5, "D5"), (.5, "F5"), (2, "E5")],
        [(1.5, "E5"), (.5, "G5"), (2, "B5")], [(.5, "A5"), (.5, "G5"), (.5, "E5"), (.5, "C#5"), (2, "D5")],
        [(1, "A5"), (.5, "G5"), (.5, "F5"), (2, "D5")], [(.5, "B4"), (.5, "D5"), (.5, "F5"), (.5, "A5"), (2, "G5")],
        [(1.5, "E5"), (.5, "D5"), (2, "C5")], [(4, None)],
    ]
    bass, comp = [], []
    for bar in range(28):
        name = cycle[bar % 4]
        bass += [(c.at(bar, beat), walk[name][beat], 0.68, c.beat * 0.86) for beat in range(4)]
        comp += [(c.at(bar, beat), n, 0.5, c.beat * 0.5) for beat in (0.0, 2.5) for n in voicings[name]]
    ride = c.pulse(4, 24, [0, 1, 1.5, 2, 3, 3.5], 90, 0.6, 0.05)
    last = [(c.at(28), n, 0.55, c.bar * 2) for n in [36, 52, 55, 59, 62, 69]]
    return c, [
        part("tines", "Tine Jazz", comp + last, 1.0, (0, 30), "ambience_scene=13", "ambience_level=0.18", "ambience_distance=0.4"),
        part("bass", "Upright Bass Synth", bass, 1.1, (0, 28)),
        part("ride", "Sub Bass", ride, 3.0, (4, 28), *HAT),
        part("vibes", "Vibes in a Hall", c.line(head, 4, 0.66) + c.line(head, 12, 0.7, 12) + c.line(head, 20, 0.62), 1.3, (4, 30)),
        part("glow", "Candlelight", c.chords(voicings, cycle, 12, 8, 0.5, 12), 0.6, (12, 22)),
    ], c.at(30) + tail


# ---- Rain Room: felt piano by a window -----------------------------------------------------------

def rain_room(tail: float = 10.0):
    c = Clock(66)
    hands = {"Am": [33, 45, 52, 60], "F": [29, 41, 48, 57], "C": [36, 43, 52, 60], "G": [31, 43, 50, 59], "Em": [28, 40, 47, 55]}
    cycle = ["Am", "F", "C", "G", "Am", "F", "C", "Em"]
    tune = [
        [(3, "E5"), (1, "C5")], [(2, "A4"), (2, "C5")], [(3, "G5"), (1, "E5")], [(4, "D5")],
        [(2, "E5"), (1, "G5"), (1, "A5")], [(3, "C6"), (1, "A5")], [(2, "G5"), (2, "E5")], [(4, "B4")],
    ]
    left = []
    for bar in range(20):
        hand = hands[cycle[bar % 8]]
        for step, voice in enumerate([0, 2, 3, 2, 1, 2, 3, 2]):
            left.append((c.at(bar, step / 2) + c.human.uniform(-0.008, 0.008), hand[voice], 0.4 + (0.08 if step == 0 else 0), c.beat * 1.6))
    close = [(c.at(20) + 0.05 * i, n, 0.42, 7.0) for i, n in enumerate([33, 45, 52, 60, 64, 69])]
    return c, [
        part("piano", "Midnight Felt", left + c.line(tune, 4, 0.5, legato=1.0) + c.line(tune, 12, 0.56, legato=1.0) + close, 1.3, (0, 25),
             "ambience_scene=14", "ambience_scene2=1", "ambience_level=0.42", "ambience_duck=0.2"),
        part("snow", "Snowfall", c.chords(hands, cycle, 8, 12, 0.5, 24), 0.7, (8, 22)),
        part("cello", "Cello Section", [(c.at(bar), hands[cycle[bar % 8]][0] + 12, 0.5, c.bar - 0.1) for bar in range(12, 20)], 1.4, (12, 21)),
    ], c.at(22) + tail


PIECES = {"Neon Drive": neon_drive, "Cathedral": cathedral, "Paris Night": paris_night, "Blue Hour": blue_hour, "Rain Room": rain_room}


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("out")
    ap.add_argument("--only")
    ap.add_argument("--keep")
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    for name, piece in PIECES.items():
        if a.only and a.only != name:
            continue
        clock, parts, seconds = piece()
        print(name)
        slug = name.lower().replace(" ", "_")
        build(parts, seconds, os.path.join(a.out, slug + ".wav"), os.path.join(a.keep or tempfile.mkdtemp(), slug), clock.bpm, clock.bar)


if __name__ == "__main__":
    main()

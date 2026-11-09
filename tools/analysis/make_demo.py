#!/usr/bin/env python3
"""Write the demo song: J. S. Bach, Prelude in C major, BWV 846 (1722, public domain).

The notes are typed in from the harmony of each bar, not taken from anyone's MIDI file, and then
played with a little life: dynamics that follow the harmony, a slowing at the end and small human
timing. Output: a Standard MIDI File for Open Take, and a --seq string for hk_render.

Usage: python3 -P tools/analysis/make_demo.py demos/prelude_in_c.mid [--seq out.txt] [--bpm 66]
       python3 -P tools/analysis/make_demo.py prelude_written.mid --written   (as notated, for a score)
"""
from __future__ import annotations

import argparse
import random
import re
import struct

SEMITONES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}


def midi(name: str) -> int:
    match = re.fullmatch(r"([A-G])([#b]?)(\d)", name)
    assert match, name
    letter, accidental, octave = match.groups()
    return 12 * (int(octave) + 1) + SEMITONES[letter] + {"": 0, "#": 1, "b": -1}[accidental]


# Each bar is five notes, which the pattern below spreads over sixteenths.
BARS = """
C4 E4 G4 C5 E5 | C4 D4 A4 D5 F5 | B3 D4 G4 D5 F5 | C4 E4 G4 C5 E5
C4 E4 A4 E5 A5 | C4 D4 F#4 A4 D5 | B3 D4 G4 D5 G5 | B3 C4 E4 G4 C5
A3 C4 E4 G4 C5 | D3 A3 D4 F#4 C5 | G3 B3 D4 G4 B4 | G3 Bb3 E4 G4 C#5
F3 A3 D4 A4 D5 | F3 Ab3 D4 F4 B4 | E3 G3 C4 G4 C5 | E3 F3 A3 C4 F4
D3 F3 A3 C4 F4 | G2 D3 G3 B3 F4 | C3 E3 G3 C4 E4 | C3 G3 Bb3 C4 E4
F2 F3 A3 C4 E4 | F#2 C3 A3 C4 Eb4 | Ab2 F3 B3 C4 D4 | G2 F3 G3 B3 D4
G2 E3 G3 C4 E4 | G2 D3 G3 C4 F4 | G2 D3 G3 B3 F4 | G2 Eb3 A3 C4 F#4
G2 E3 G3 C4 G4 | G2 D3 G3 C4 F4 | G2 D3 G3 B3 F4 | C2 C3 G3 Bb3 E4
"""
# The last three bars leave the pattern: a run up, a run down, and the final chord.
BAR_33 = "F3 A3 C4 F4 C4 A3 C4 A3 F3 A3 F3 D3 F3 D3".split()
BAR_34 = "G4 B4 D5 F5 D5 B4 D5 B4 G4 B4 D4 F4 E4 D4".split()
LAST_CHORD = "C2 C3 E4 G4 C5".split()
PATTERN = (0, 1, 2, 3, 4, 2, 3, 4)  # one half bar, in sixteenths


def shape(bar: int) -> float:
    """Dynamics, 0..1 of the way up: a long rise to the dominant pedal, then settling."""
    if bar < 12:
        return 0.1 + 0.25 * bar / 12
    if bar < 24:
        return 0.35 + 0.45 * (bar - 12) / 12
    return 0.8 - 0.4 * (bar - 24) / 8


def release_before_restrike(notes: list[tuple[float, int, float, float]]) -> list[tuple[float, int, float, float]]:
    """Ends each note just before the same key is struck again.

    A note-off that lands after the next strike of that key would damp the new note at once, which
    sounds like a short beep.
    """
    notes = sorted(notes)
    last_seen: dict[int, int] = {}
    fixed = list(notes)
    for index, (start, note, _, _) in enumerate(notes):
        if note in last_seen:
            earlier = last_seen[note]
            t, n, v, length = fixed[earlier]
            fixed[earlier] = (t, n, v, min(length, max(0.02, start - t - 0.002)))
        last_seen[note] = index
    return fixed


def performance(bpm: float) -> list[tuple[float, int, float, float]]:
    """(start seconds, note, velocity 0..1, length seconds), played by a person."""
    human = random.Random(846)
    bars = [[midi(n) for n in bar.split()] for bar in BARS.replace("\n", "|").split("|") if bar.strip()]
    assert len(bars) == 32
    sixteenth = 60.0 / bpm / 4
    played = []
    now = 0.0

    def play(at: float, note: int, velocity: float, length: float) -> None:
        played.append((max(0.0, at + human.uniform(-0.004, 0.004)), note,
                       min(1.0, velocity + human.uniform(-0.02, 0.02)), length))

    for bar, notes in enumerate(bars):
        step = sixteenth * (1.0 + 0.012 * max(0, bar - 26))  # broadens towards the end
        level = 0.42 + 0.3 * shape(bar)
        for half in range(2):
            for index, voice in enumerate(PATTERN):
                at = now + index * step
                # Each note rings to the end of the half bar, as the score's held basses do.
                length = (8 - index) * step + 0.03
                accent = 0.06 if index == 0 else (-0.05 if voice in (0, 1) else 0.0)
                play(at, notes[voice], level + accent + 0.02 * (voice - 2), length)
            now += 8 * step

    step = sixteenth * 1.25
    bass = 16 * step
    play(now, midi("C2"), 0.5, bass)
    play(now + step, midi("C3"), 0.46, bass - step)
    for index, name in enumerate(BAR_33):
        play(now + (index + 2) * step, midi(name), 0.46 - 0.004 * index, step * 1.6)
    now += bass
    step *= 1.12
    bass = 16 * step
    play(now, midi("C2"), 0.46, bass)
    play(now + step, midi("B2"), 0.42, bass - step)
    for index, name in enumerate(BAR_34):
        play(now + (index + 2) * step, midi(name), 0.44 - 0.005 * index, step * 1.6)
    now += bass + step  # a breath before the last chord
    for index, name in enumerate(LAST_CHORD):
        play(now + 0.03 * index, midi(name), 0.5, 4.5 - 0.03 * index)
    return release_before_restrike(played)


def vlq(n: int) -> bytes:
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(out))


def write_midi(path: str, notes: list[tuple[float, int, float, float]]) -> None:
    ticks_per_beat, tempo_us = 480, 500_000  # 960 ticks per second
    events = []
    for start, note, velocity, length in notes:
        events.append((round(start * 960), 0x90, note, max(1, round(velocity * 127))))
        events.append((round((start + length) * 960), 0x80, note, 64))
    events.sort(key=lambda e: (e[0], e[1]))
    track = bytearray(vlq(0) + b"\xff\x51\x03" + tempo_us.to_bytes(3, "big"))
    last = 0
    for tick, status, note, value in events:
        track += vlq(tick - last) + bytes([status, note, value])
        last = tick
    track += vlq(0) + b"\xff\x2f\x00"
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, ticks_per_beat))
        f.write(b"MTrk" + struct.pack(">I", len(track)) + track)


def written() -> list[tuple[float, int, float, float, int]]:
    """The first 32 bars as notated, in quarter notes rather than seconds, with no human timing:
    (start beat, note, velocity, length in beats, hand). As Bach wrote it, the left hand (1) holds
    the two lower notes and the right (0) plays the three upper ones as sixteenths."""
    bars = [[midi(n) for n in bar.split()] for bar in BARS.replace("\n", "|").split("|") if bar.strip()]
    notes = []
    for bar, chord in enumerate(bars):
        for half in range(2):
            start = bar * 4 + half * 2
            for index, voice in enumerate(PATTERN):
                left = voice < 2
                notes.append((start + index * 0.25, chord[voice], 0.6, (8 - index) * 0.25 if left else 0.25,
                              1 if left else 0))
    return notes


def write_written_midi(path: str, notes: list[tuple[float, int, float, float, int]], bpm: float) -> None:
    """A score-ready file (format 1): its tempo and a 4/4 time signature, the notes on the beat,
    a track for each hand."""
    ticks = 480
    tracks = []
    for hand in (0, 1):
        events = []
        for start, note, velocity, length, which in notes:
            if which != hand:
                continue
            events.append((round(start * ticks), 0x90, note, max(1, round(velocity * 127))))
            events.append((round((start + length) * ticks), 0x80, note, 64))
        events.sort(key=lambda e: (e[0], e[1] == 0x90))
        track = bytearray()
        if hand == 0:
            tempo_us = round(60e6 / bpm)
            track += vlq(0) + b"\xff\x51\x03" + tempo_us.to_bytes(3, "big") + vlq(0) + b"\xff\x58\x04\x04\x02\x18\x08"
        last = 0
        for tick, status, note, value in events:
            track += vlq(tick - last) + bytes([status, note, value])
            last = tick
        track += vlq(0) + b"\xff\x2f\x00"
        tracks.append(track)
    with open(path, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 1, len(tracks), ticks))
        for track in tracks:
            f.write(b"MTrk" + struct.pack(">I", len(track)) + track)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("out")
    ap.add_argument("--seq", help="also write a --seq string for hk_render")
    ap.add_argument("--bpm", type=float, default=66)
    ap.add_argument("--written", action="store_true",
                    help="write the notes as notated, in time with a 4/4 meter, for the score view")
    a = ap.parse_args()
    if a.written:
        write_written_midi(a.out, written(), a.bpm)
        print(f"written, {a.out}")
        return
    notes = performance(a.bpm)
    write_midi(a.out, notes)
    if a.seq:
        with open(a.seq, "w") as f:
            f.write(",".join(f"{t:.3f}:{n}:{v:.3f}:{d:.3f}" for t, n, v, d in notes))
    print(f"{len(notes)} notes, {max(t + d for t, _, _, d in notes):.0f} s: {a.out}")


if __name__ == "__main__":
    main()

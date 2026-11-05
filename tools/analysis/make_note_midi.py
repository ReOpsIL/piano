#!/usr/bin/env python3
"""Write a Standard MIDI File of isolated test notes (for rendering reference instruments).

Each note is held for --hold seconds followed by --gap seconds of silence, so the rendered
audio can be cut into single notes (see split_notes.py). Output: format 0, 960 ticks per second.

Usage: python3 -P tools/analysis/make_note_midi.py OUT.mid --velocity 76 --notes 21,24,27,...
"""
from __future__ import annotations

import argparse
import struct

TICKS_PER_BEAT = 480
TEMPO_US = 500_000  # 120 bpm -> 960 ticks per second
TICKS_PER_SEC = TICKS_PER_BEAT * 1_000_000 // TEMPO_US


def vlq(n: int) -> bytes:
    out = [n & 0x7F]
    n >>= 7
    while n:
        out.append((n & 0x7F) | 0x80)
        n >>= 7
    return bytes(reversed(out))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("out")
    ap.add_argument("--notes", required=True)
    ap.add_argument("--velocity", type=int, default=76)
    ap.add_argument("--hold", type=float, default=4.0)
    ap.add_argument("--gap", type=float, default=2.0)
    a = ap.parse_args()

    events = bytearray()
    events += vlq(0) + b"\xff\x51\x03" + TEMPO_US.to_bytes(3, "big")
    pending = 0
    for note in (int(n) for n in a.notes.split(",")):
        events += vlq(pending) + bytes([0x90, note, a.velocity])
        events += vlq(int(a.hold * TICKS_PER_SEC)) + bytes([0x80, note, 0])
        pending = int(a.gap * TICKS_PER_SEC)
    events += vlq(pending) + b"\xff\x2f\x00"
    with open(a.out, "wb") as f:
        f.write(b"MThd" + struct.pack(">IHHH", 6, 0, 1, TICKS_PER_BEAT))
        f.write(b"MTrk" + struct.pack(">I", len(events)) + events)


if __name__ == "__main__":
    main()

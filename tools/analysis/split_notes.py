#!/usr/bin/env python3
"""Cut a rendered test-note sequence (from make_note_midi.py) into single-note WAV files and
register them in reference/manifest.json as a new reference source.

Usage: python3 -P tools/analysis/split_notes.py RENDER.wav --notes 21,24,... --dynamic mf
           --source pianoteq_ny_d --model "Pianoteq 9 NY Steinway D (dry)" [--hold 4 --gap 2]
"""
from __future__ import annotations

import argparse
import json
import os

import numpy as np
from scipy.io import wavfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
NAMES = ["C", "Cs", "D", "Ds", "E", "F", "Fs", "G", "Gs", "A", "As", "B"]


def note_name(midi: int) -> str:
    return f"{NAMES[midi % 12]}{midi // 12 - 1}"


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("render")
    ap.add_argument("--notes", required=True)
    ap.add_argument("--dynamic", required=True)
    ap.add_argument("--source", required=True)
    ap.add_argument("--model", required=True)
    ap.add_argument("--attribution", default="Modartt Pianoteq")
    ap.add_argument("--hold", type=float, default=4.0)
    ap.add_argument("--gap", type=float, default=2.0)
    a = ap.parse_args()

    fs, data = wavfile.read(a.render)
    out_dir = os.path.join(ROOT, "reference", a.source, "wav")
    os.makedirs(out_dir, exist_ok=True)
    manifest_path = os.path.join(ROOT, "reference", "manifest.json")
    manifest = json.load(open(manifest_path))
    manifest = [e for e in manifest if not (e["source"] == a.source and e["dynamic"] == a.dynamic)]

    step = a.hold + a.gap
    for i, midi in enumerate(int(n) for n in a.notes.split(",")):
        start = int(i * step * fs)
        seg = data[start: start + int(step * fs)]
        name = note_name(midi)
        rel = os.path.join(a.source, "wav", f"{name}_{a.dynamic}.wav")
        wavfile.write(os.path.join(ROOT, "reference", rel), fs, seg)
        manifest.append({
            "source": a.source, "piano_model": a.model, "license": "Rendered locally with the user's licensed copy; not redistributed",
            "attribution": a.attribution, "url": "", "note": name.replace("s", "#"), "midi": midi,
            "dynamic": a.dynamic, "velocity_layer": None, "wav_path": rel, "duration_s": round(len(seg) / fs, 3),
            "channels": int(seg.shape[1]) if seg.ndim == 2 else 1,
        })
    json.dump(manifest, open(manifest_path, "w"), indent=1)
    print(f"wrote {len(a.notes.split(','))} notes to {out_dir}")


if __name__ == "__main__":
    main()

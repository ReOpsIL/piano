#!/usr/bin/env python3
"""Compare engine renders against reference recordings.

For every selected reference note the engine renders the same key at a matched
velocity (room, noises off) and both files are analysed identically. The
report lists inharmonicity, tuning stretch, attack spectral tilt, spectral
centroid and per-partial decay rates side by side, plus summary deltas that
guide edits to engine/src/model/CalibrationData.h.

Usage:
    python3 -I tools/analysis/compare.py [--source iowa_mis|salamander] [--dyn mf]
        [--notes C2,C4] [--out docs/calibration_report.md] [--param id=value ...]
"""
from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)

from pianoanalysis.features import PARTIALS_FOR_DECAY, analyze_note  # noqa: E402

RENDER = os.path.join(ROOT, "build", "engine", "hk_render")
VELOCITY = {"pp": 0.3, "mf": 0.6, "ff": 0.9, "v4": 0.25, "v8": 0.5, "v12": 0.75, "v16": 1.0}


def ref_dynamic(entry: dict) -> str:
    layer = entry.get("velocity_layer")
    return f"v{layer}" if layer else entry["dynamic"]


def render(midi: int, velocity: float, seconds: float, out: str, params: list[str], preset: str | None = None) -> None:
    cmd = [RENDER, "--out", out, "--notes", f"{midi}:{velocity}", "--hold", f"{seconds:.2f}", "--tail", "0",
           "--param", "reverb_mix=0", "--param", "mechanical_noise=0", "--param", "hammer_knock=0"]
    if preset:
        cmd += ["--preset", preset]
    for p in params:
        cmd += ["--param", p]
    subprocess.run(cmd, check=True, capture_output=True)


def fmt(v: float, digits: int = 1) -> str:
    return "—" if v is None or (isinstance(v, float) and math.isnan(v)) else f"{v:.{digits}f}"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--source", default=None, help="iowa_mis or salamander (default: both)")
    ap.add_argument("--dyn", default=None, help="comma list of dynamics/layers, e.g. mf,v8")
    ap.add_argument("--notes", default=None, help="comma list of note names, e.g. C2,C4")
    ap.add_argument("--out", default=os.path.join(ROOT, "docs", "calibration_report.md"))
    ap.add_argument("--json", default=None, help="optional JSON dump of all features")
    ap.add_argument("--param", action="append", default=[], help="engine parameter override id=value")
    ap.add_argument("--preset", default=None, help="compare this factory preset instead of the default piano")
    ap.add_argument("--seconds", type=float, default=8.0)
    args = ap.parse_args()

    with open(os.path.join(ROOT, "reference", "manifest.json")) as f:
        manifest = json.load(f)
    dyns = set(args.dyn.split(",")) if args.dyn else None
    notes = set(args.notes.split(",")) if args.notes else None
    entries = [e for e in manifest
               if (args.source is None or e["source"] == args.source)
               and (dyns is None or ref_dynamic(e) in dyns)
               and (notes is None or e["note"] in notes)]
    entries.sort(key=lambda e: (e["source"], e["midi"], VELOCITY.get(ref_dynamic(e), 0)))
    if not entries:
        print("no matching reference notes", file=sys.stderr)
        return 1

    rows, dump = [], []
    with tempfile.TemporaryDirectory() as tmp:
        for e in entries:
            dyn = ref_dynamic(e)
            vel = VELOCITY.get(dyn, 0.6)
            ref = analyze_note(os.path.join(ROOT, "reference", e["wav_path"]), e["midi"], args.seconds)
            out = os.path.join(tmp, f"m{e['midi']}_{dyn}.wav")
            render(e["midi"], vel, args.seconds, out, args.param, args.preset)
            mod = analyze_note(out, e["midi"], args.seconds)
            rows.append((e, dyn, ref, mod))
            dump.append({"source": e["source"], "note": e["note"], "dyn": dyn,
                         "reference": ref.to_dict(), "model": mod.to_dict()})
            print(f"analysed {e['source']} {e['note']} {dyn}", file=sys.stderr)

    lines = ["# Calibration report", "",
             "Reference recordings vs. engine renders (room and action noises off).",
             "Decay rates in dB/s (higher = faster); attack tilt in dB/octave over the partial series.", ""]
    lines += ["## Tuning, inharmonicity and brightness", "",
              "| source | note | dyn | B ref | B model | stretch ref (ct) | stretch model | tilt ref | tilt model | centroid ref | centroid model |",
              "|---|---|---|---|---|---|---|---|---|---|---|"]
    for e, dyn, r, m in rows:
        lines.append(f"| {e['source']} | {e['note']} | {dyn} | {r.B:.2e} | {m.B:.2e} | {fmt(r.stretch_cents)} | "
                     f"{fmt(m.stretch_cents)} | {fmt(r.attack_slope_db_per_oct)} | {fmt(m.attack_slope_db_per_oct)} | "
                     f"{r.centroid_hz:.0f} | {m.centroid_hz:.0f} |")
    lines += ["", "## Partial decay rates (early window / late window, dB/s)", "",
              "| source | note | dyn | " + " | ".join(f"p{k} ref | p{k} model" for k in PARTIALS_FOR_DECAY[:5]) + " |",
              "|---|---|---|" + "---|---|" * 5]
    for e, dyn, r, m in rows:
        cells = []
        for k in PARTIALS_FOR_DECAY[:5]:
            cells.append(f"{fmt(r.decay_early.get(k))}/{fmt(r.decay_late.get(k))}")
            cells.append(f"{fmt(m.decay_early.get(k))}/{fmt(m.decay_late.get(k))}")
        lines.append(f"| {e['source']} | {e['note']} | {dyn} | " + " | ".join(cells) + " |")
    lines += ["", "## Attack partial amplitudes (dB re strongest, partials 1..12)", ""]
    for e, dyn, r, m in rows:
        lines.append(f"- **{e['source']} {e['note']} {dyn}**")
        lines.append(f"  - ref:   {' '.join(f'{v:6.1f}' for v in r.attack_db[:12])}")
        lines.append(f"  - model: {' '.join(f'{v:6.1f}' for v in m.attack_db[:12])}")

    os.makedirs(os.path.dirname(args.out), exist_ok=True)
    with open(args.out, "w") as f:
        f.write("\n".join(lines) + "\n")
    if args.json:
        with open(args.json, "w") as f:
            json.dump(dump, f, indent=1)
    print(f"wrote {args.out}", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())

#!/usr/bin/env python3
"""Key-by-key summary of a compare.py JSON dump (model vs. one reference instrument).

For every key: inharmonicity ratio, stretch difference, attack-tilt difference, prompt-decay
ratio of partial 1, between-partial ("ringing") difference, loudness difference (each side
relative to its own median, so absolute gain does not matter) and the mean absolute
difference of the attack partial levels 1-8. Prints per-octave medians and flags keys that
deviate strongly. Use it to find *which* keys or registers sound different.

Usage: python3 -P tools/analysis/key_report.py compare.json [--keys]
"""
from __future__ import annotations

import argparse
import json
import math
import statistics as st


def safe(v):
    return v if isinstance(v, (int, float)) and math.isfinite(v) else float("nan")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("json")
    ap.add_argument("--keys", action="store_true", help="print every key")
    a = ap.parse_args()
    data = json.load(open(a.json))
    ref_rms = st.median(d["reference"]["rms_db"] for d in data)
    mod_rms = st.median(d["model"]["rms_db"] for d in data)
    rows = []
    for d in data:
        r, m = d["reference"], d["model"]
        midi = r["midi"]
        def p1(x):
            return safe(x["decay_early"].get("1", float("nan")))
        attack = [abs(x - y) for x, y in zip(r["attack_db"][:8], m["attack_db"][:8])]
        rows.append({
            "midi": midi, "note": d["note"],
            "B": safe(m["B"] / r["B"]) if r["B"] > 0 else float("nan"),
            "stretch": safe(m["stretch_cents"] - r["stretch_cents"]),
            "tilt": safe(m["attack_slope_db_per_oct"] - r["attack_slope_db_per_oct"]),
            "decay": safe(p1(m) / p1(r)) if p1(r) > 0.3 and p1(m) > 0.3 else float("nan"),
            "ringing": safe(m["ringing_db"] - r["ringing_db"]),
            "loud": safe((m["rms_db"] - mod_rms) - (r["rms_db"] - ref_rms)),
            "partials": st.mean(attack) if attack else float("nan"),
        })
    rows.sort(key=lambda x: x["midi"])

    def fmt(v, f="{:+5.1f}"):
        return "  —  " if not math.isfinite(v) else f.format(v)

    head = "B ratio  stretch  tilt   p1 decay  ringing  loudness  partials"
    if a.keys:
        print(f"key  {head}")
        for x in rows:
            print(f"{x['note']:>4} {fmt(x['B'], 'x{:4.2f}')}  {fmt(x['stretch'])}  {fmt(x['tilt'])}  {fmt(x['decay'], 'x{:4.2f}')}  "
                  f"{fmt(x['ringing'])}   {fmt(x['loud'])}   {fmt(x['partials'], '{:5.1f}')}")
    print(f"\nper octave (median)      {head}")
    for lo in range(21, 109, 12):
        sel = [x for x in rows if lo <= x["midi"] < lo + 12]
        def med(k):
            vals = [x[k] for x in sel if math.isfinite(x[k])]
            return st.median(vals) if vals else float("nan")
        print(f"MIDI {lo:3d}-{min(lo + 11, 108):3d} ({sel[0]['note']}-{sel[-1]['note']}) "
              f"{fmt(med('B'), 'x{:4.2f}')}  {fmt(med('stretch'))}  {fmt(med('tilt'))}  {fmt(med('decay'), 'x{:4.2f}')}  "
              f"{fmt(med('ringing'))}   {fmt(med('loud'))}   {fmt(med('partials'), '{:5.1f}')}")
    flags = [x for x in rows if (math.isfinite(x["B"]) and not 0.5 < x["B"] < 2.0) or abs(x["loud"]) > 6
             or (math.isfinite(x["ringing"]) and x["ringing"] > 10) or x["partials"] > 10]
    print(f"\nflagged keys ({len(flags)}): " + ", ".join(x["note"] for x in flags))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

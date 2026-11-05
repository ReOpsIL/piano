# Calibration

The default instrument is defined by smooth per-key curves in
`engine/src/model/CalibrationData.h` plus a generated per-key level table in
`engine/src/model/VoicingTable.h`. The curves started from published concert-grand
acoustics and were then fitted against recordings of two real pianos:

- **Iowa MIS**: Steinway Model B, pp/mf/ff, fixed recording gain (so it is used for loudness)
- **Salamander V3**: Yamaha C5, 4 velocity layers, normalised per file (so it is used for spectra and decays only)

The same analysis code measures both the references and the engine renders, so systematic
analysis errors cancel out.

## Workflow

```sh
cmake --build build -j                                                # engine + hk_render
python3 -P tools/analysis/compare.py --source iowa_mis --dyn mf,ff    # side-by-side report
python3 -P tools/analysis/compare.py --source salamander_v3 --dyn v8,v16
# edit CalibrationData.h, rebuild, compare again ...
python3 -P tools/analysis/voice_keys.py                               # re-voice loudness (always last)
```

`compare.py` renders each reference note at a matched velocity, with the room, action noises
and sympathetic resonance switched off. It analyses both files identically and writes a
markdown report (and optionally JSON). The analysis library in `tools/analysis/pianoanalysis/`
measures:

| Measurement | Method |
|---|---|
| f0 and inharmonicity B | grid search maximising the whitened spectral peak prominence at `n f0 sqrt(1+Bn²)`, refined by peak picking and a least-squares fit of `(f_n/n)² = f0² + f0²B n²` |
| Stretch | partial 1 relative to equal temperament (A4 = 440) |
| Partial envelopes | heterodyne each partial to DC and low-pass it, which is robust to beating |
| Decay rates | dB/s regression in an early (prompt sound) and a late (aftersound) window, ignoring data near the noise floor |
| Attack spectrum and tilt | partial levels 50–150 ms after the onset; dB/octave regression |
| Centroid and RMS | first 300 ms and first 500 ms respectively |

Python dependencies: numpy and scipy only. Run with `-P` so the working directory is not on
`sys.path` (the reference folder contains downloaded data).

## What the fit changed, and why

| Curve / mechanism | Finding against the references | Change |
|---|---|---|
| Inharmonicity B | Literature curve was already within ~20–30 %. | Kept. |
| Stretch tuning | The bass was over-stretched and the treble under-stretched. | Replaced the polynomial with a table: A0 −19 ct … C7 +21 ct, C8 +42 ct. |
| Prompt decay (`kAdmittanceScale`) | The treble decayed 3–5× too fast and the bass 3× too fast. | Per-key bridge admittance: low on the bass bridge, highest around C4, falling towards the treble. |
| Aftersound | The model had almost none; the real pianos show 0–5 dB/s late decay. | Added the horizontal polarisation (one weakly coupled mode per partial) and uneven hammer contact across the unison strings. |
| String losses b1, b3 | The aftersound decayed too fast. | Refitted b1 to the late p1 decay and b3 to the late p2–p6 decay. |
| Hammer contact times | The treble was much too bright. | Lengthened the treble contacts slightly, and low-passed the reflected waves in the hammer simulation (dispersion), which removed jagged forte pulses. |
| Treble voicing low-pass | Above C6 both pianos radiate an almost pure fundamental (partial 2 is 26–39 dB down). | Added a per-key 8th-order low-pass on the partial weights. It stands in for needled felt and the weak radiation of the treble bridge area. |
| Soundboard radiation | Bass fundamentals were 10–15 dB too strong. | 6th-order high-pass at 120 Hz (acoustic short-circuit of the unbaffled board). |
| Soundboard direct path | Random modal peaks and dips (±10 dB) dominated sparse treble notes. | Added a smooth direct-radiation component (60 % of the modal energy). |
| Loudness balance | The treble was 12–16 dB too quiet and individual keys swung by ±7 dB. | Generated `VoicingTable.h` from the Iowa level curve. Residual error is 0 dB at velocity 0.6. |

## Key-to-key consistency (fixes after listening feedback)

Listening feedback said some notes sounded "like springs", others "like guitar strings", and
neighbours didn't match. `tools/analysis/key_scan.py` turned that into measurements over all 88
keys and found three causes:

| Symptom | Cause | Fix |
|---|---|---|
| Top two octaves got *brighter* as they decayed (up to 4×): a ringing low "boing" under the note | The hammer's quasi-static push on the string reached the bridge and excited the long low soundboard modes; the treble loudness trims then amplified it by 20–30 dB | 2nd-order high-pass at ½·f0 on each string's bridge output (the Knock control models the real thump); somewhat more damped in-situ soundboard; stronger direct radiation path |
| Single keys metallic and plinky (C1, E1, F2 …), brightness jumping up to 1.7 octaves between neighbours | The felt-stiffness fit bisected a non-monotonic function (re-contacts after the hammer bounces) and ran away to ~10⁷× stiffer felt on some keys | Fit on the first contact with grid bracketing, then smooth the force at a reference compression across neighbouring keys (median of 7 plus a 5-key mean) |
| One note thin and twangy (F3: fundamental dying 11 dB faster than its overtones) | Random per-partial bridge admittance spread was too wide (×0.4–2.4) | Spread reduced to ±15 % (clamped at 1.5 σ) |

The result: 0 of 88 keys brighten as they decay (previously 17); the median brightness step
between neighbours is 0.1 octave, with a maximum of 0.58 (A5, a soundboard dip), down from
1.66.

## The bass register ("sounds like a bass guitar")

`tools/analysis/band_balance.py` compares third-octave spectral balance against both reference
pianos for all bass references (A0–B3). It showed a bass made almost entirely of mid-range: no
deep foundation, and a top end that died at once.

| Finding | Fix |
|---|---|
| A bug cut the bass above 2.7–6.5 kHz: the treble voicing low-pass is defined relative to f1, and its "no effect" value (100 × f1) became a real 8th-order low-pass for bass keys | The voicing filter is now inactive outside the treble table range |
| The 40–100 Hz foundation was 15–45 dB short | Soundboard radiation high-pass relaxed from 6th order at 120 Hz to 2nd order at 45 Hz |
| Bass upper partials died too fast (b3 had only been constrained by partials 1–6) | Bass b3 lowered about 6×, fitted to the 1–8 kHz sustain balance |
| No longitudinal vibration or phantom partials (the 1–2 kHz clang of a piano bass) | Tension-modulation term (square of the normalised motion) driving the longitudinal modes c_L/2L, plus a broadband phantom share; the new "Phantom" control (default ≈ −17 dB at ff, −29 dB at mf for C2) |

Bass attack balance, model minus reference (dB):

| Band | Before | After |
|---|---|---|
| 39–62 Hz | −13 to −39 | −12 to +9 |
| 2.5–6.3 kHz | −1 to −29 | −3 to +1 |
| Sustain, 2.5–5 kHz | −20 to −50 | −5 to −7 |

**Still open:** the sustain at 40–80 Hz and 1–2 kHz remains low relative to the 125–800 Hz
band. Per-partial decay rates match the references, but the model's low-mid partials in the
bass sustain somewhat longer than the real ones (C2 partials 8–12: about 10 vs 15 dB/s). A
frequency-dependent soundboard admittance (stiffness-controlled below ~150 Hz) is the likely
next step.

Pianoteq's Model D page publishes only full music demos, loaded through a JavaScript player, and
no isolated notes, so the comparison uses the real Steinway B and Yamaha C5 recordings. A
Pianoteq trial export of single bass notes could be added to `reference/` and analysed with the
same tools.

## Current agreement (median over all compared notes)

| Metric | vs. Iowa Steinway B | vs. Salamander Yamaha C5 |
|---|---|---|
| Inharmonicity B | ×1.36 | ×1.45 |
| Stretch, partial 1 | 2.0 ct | 2.5 ct |
| Attack spectral tilt | 3.8 dB/oct | 3.9 dB/oct |
| Partial-1 prompt decay rate | ×1.54 | ×1.82 |

(B reads slightly higher since phantom partials were added: they sit close to the transverse
partials and pull the peak-picking fit.)

For scale, the two real pianos differ from *each other* by similar or larger amounts: up to
10–20 dB in individual upper partials, and 2× in decay rates. The full tables are in
`calibration_report_iowa.md` and `calibration_report_salamander.md`.

## Known limitations

- Single-note analysis of the extreme treble (B7, C8) is unreliable: there are only 1–2
  partials, and the Salamander C8 sample is about 90 cents sharp.
- Decay regressions through strong beats are noisy. Look at trends across notes, not at
  individual cells.
- Velocity mapping is not calibrated: the reference dynamics (pp/mf/ff, layers) have no known
  hammer speeds. The velocity curve is a playability choice (`velocity_curve` parameter).
- Not modelled yet: longitudinal string modes and phantom partials (an important part of the
  bass "growl"), duplex scaling, and pedal-down string-to-string coupling beyond the
  sympathetic bank.

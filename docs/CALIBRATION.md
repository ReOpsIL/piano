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
| Soundboard radiation | Bass fundamentals were 10–15 dB too strong. | 6th-order high-pass at 120 Hz (acoustic short-circuit of the unbaffled board). Later relaxed, then replaced: see "Bass fundamentals and the case". |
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
| The 40–100 Hz foundation was 15–45 dB short | Soundboard radiation high-pass relaxed from 6th order at 120 Hz to 2nd order at 45 Hz. This treated the wrong cause: see "Bass fundamentals and the case" |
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

## Comparison with Pianoteq 9 NY Steinway D (all 88 keys)

The user's own licensed Pianoteq 9 is used as a third reference. It is the Model D, a 9-ft
Steinway D, which our default "Concert Grand" is meant to resemble. The renders stay local
(`reference/pianoteq_ny_d/`, gitignored). The procedure:

```sh
# 1. Dry reference preset: load "NY Steinway Model D", switch reverb and limiter off, save.
Pianoteq --headless --serve 127.0.0.1:8081 &
#    JSON-RPC: loadPreset {"name": "NY Steinway Model D"},
#    setParameters {"list": [{"id": "reverb_switch", "text": "Off"}, {"id": "limiter_switch", "text": "Off"}]},
#    savePreset ["zz HK Reference NY D", "My Presets", "full"], quit
# 2. All 88 keys at mf (76) and ff (114), 3 s each + 1.5 s gap.
python3 -P tools/analysis/make_note_midi.py all_v76.mid --velocity 76 --notes 21,...,108 --hold 3 --gap 1.5
Pianoteq --headless --fxp "zz HK Reference NY D.fxp" --midi all_v76.mid --wav all_v76.wav --rate 48000 --bit-depth 24
python3 -P tools/analysis/split_notes.py all_v76.wav --notes 21,...,108 --dynamic mf --source pianoteq_ny_d \
    --model "Pianoteq 9 NY Steinway D (dry)" --hold 3 --gap 1.5
# 3. Compare and summarise.
python3 -P tools/analysis/compare.py --source pianoteq_ny_d --dyn mf --seconds 4.4 --json pt.json
python3 -P tools/analysis/key_report.py pt.json --keys
```

Findings and changes:

| Finding (vs. Model D) | Change |
|---|---|
| Bass inharmonicity 2.0–2.9× too high from A0 to A#1 (the curve came from shorter grands), giving an over-stretched, twangy, spring-like bass | Inharmonicity curve refitted key by key to the Model D. Now ×0.96–1.01 from A0 to G#7 |
| Strings matched partial by partial, yet the band balance was low below the fundamental: energy below 0.8·f0 was a median 14 dB under the Model D's (no wooden "body") | Hammer and key-bed knock 5× stronger, Knock default 0.35 → 0.55. Now −1.6 dB median |
| Isolated ringing on some middle keys (B2, E3, A3, C4, D4, B4: +13 to +23 dB between-partial energy) whenever a phantom sum frequency hit the narrow longitudinal resonance | Longitudinal T60 0.6 → 0.15 s (broad resonance); phantom fades out from C3 to C5 |
| Deep-bass attack 4 dB/oct darker | Bass hammer contact shortened (3.6 ms at A0) |
| Treble 5–15 dB/oct darker than Pianoteq (the real recordings are darker still: distant mics) | Treble voicing low-pass moved about halfway towards Pianoteq |

Per-octave medians now (model vs. Model D, mf): inharmonicity ×0.96–1.01 from A0 to G#7,
tilt within ±3.7 dB/oct, loudness within 2.7 dB.

Remaining differences: the top two octaves are tuned 6–8 cents sharper (our stretch follows the
real recordings) and have less non-partial hammer and body energy than Pianoteq's treble. The
full per-key table is in `calibration_report_pianoteq_model_d.md`.

## C2 deep-dive and prompt-decay refit

An in-depth comparison of C2 (`tools/analysis/note_compare.py`) against Pianoteq's
NY Steinway D Classical (mf and ff, dry and with room) and both real pianos found:

- The prompt-sound decay was about 2–4× too slow: 3.5 dB/s overall in the first 1.5 s, against
  5.7–6.9 dB/s (Pianoteq) and 6.5–14 dB/s (real pianos). This was the main remaining "not a piano"
  cue: a too-even sustain.
- The fundamental was too strong (−6.5 dB re. the strongest partial, against −13.7 and −22…−26).
- The onset rose in 7.8 ms, against 15–17 ms (Pianoteq) and 36–54 ms (recordings).
- The attack was too bright (centroid 890 Hz vs. 580 Hz).

Cause: the bridge admittance had been fitted on the *fundamental* alone, which in recordings
is weak and noisy in the bass. `tools/analysis/fit_admittance.py` now fits it to the early decay of
partials 1–6 over all references (all 88 Pianoteq keys plus the real-piano notes, ±5 semitones
pooled around 16 breakpoints, damped iterations). Three iterations converged to within ±18 %
from A0 to D#7. The C2 region rose about 3.5×, while the middle register fell about 0.6×. The top
two breakpoints are capped because their fit is driven by ~8 kHz partials that cannot be measured
reliably. The C2-region hammers were also slightly softened, and the soundboard response got a
6 ms raised-cosine onset (board modes take time to respond).

C2 at mf, dry, after the refit (Pianoteq | model): first-1.5 s decay 5.7 | 7.9 dB/s; partial 2/3
prompt decay 6.4/6.0 | 5.8/6.1 dB/s; fundamental −13.7 | −10.2 dB; attack centroid 585 | 578–610 Hz;
attack time 15 | 27 ms (recordings 36–54 ms). Over all 88 keys, the early decay of the fundamental
per octave is now within ×0.9–1.4 of the Model D from A0 to G#5 (it was ×0.45–1.7).

## Bass fundamentals and the case

The radiation filter had swung between two failures: at 120 Hz the bass had no foundation, and at
45 Hz its fundamentals were too strong. `tools/analysis/partial_balance.py` (each partial as a share
of the note) and a look below the fundamental showed why: two different sounds shared one filter.

- **Partials 2 and up were already right**, within 2 dB on average. The excess was only below about
  75 Hz, and it followed frequency rather than key: fundamentals of A0-C2 were 9-26 dB too strong
  against the references, as was p2 of A0 and C1.
- **The foundation is not partials.** Real pianos keep a bed of 25-125 Hz energy under every note, at
  about -45 dB re. the note, still there 0.5 s after the strike, even on keys with no partials down
  there. The model fell to -95 to -110 dB within 60 ms: a 50 dB gap. That is the rim, case and
  key-bed ringing. The old thump was a 12 ms sine at 95-185 Hz, above the band it was meant to fill.

| Change | Why |
|---|---|
| Radiation high-pass: 4th order at 100 Hz | Fitted to the partial balance. Fundamentals of A0 fell from +26 to +16 dB, C1 from +25 to +14 |
| Soundboard modes fade below 140 Hz, leaving the smooth path | The lowest modes are sparse and narrow, so a partial landing on one was lifted at random. C2 had been right by luck, in a gap between modes |
| Case modes with a T60 of about 1 s, struck by every note | The missing bed. Now part of `CaseBody`, below |
| Thump and case radiate around the soundboard | Rim and key-bed radiate directly, so the board's high-pass must not touch them |

C2's fundamental is now -8.5 dB re. the strongest partial (Model D -10.9, real pianos -25). Attack
balance against the Model D, 39-125 Hz, is +8 to -7 dB, from +10 to -17 dB. The bed under C3 at
0.2-0.5 s is within about 11 dB of the Model D across 25-125 Hz, from over 40 dB.

Tried and rejected: a low-frequency roll-off in the bridge admittance, on the theory that low
partials decayed too fast. `band_balance.py` showed sustain at 39-79 Hz some 30 dB low, but direct
measurement showed the model's low partials decay as slowly as the Model D's or slower. The figure
is relative to the note's total, and the upper partials of the real pianos die much faster.

### The wooden box

Listening feedback asked for the resonance and power of the board and the behaviour of the case, and
the model had a gap there: the case rang only when struck. The strings never drove it, although a
real board is glued to the rim. `band_balance.py` against the Model D showed the cost: in the attack
125-250 Hz sat up to 7 dB short, and in the sustain 99-125 Hz was 15-22 dB short.

`fx/CaseBody` is now a bank of 20 modes, 32-330 Hz, running live on the bridge signal (open strings
included) as well as the strike.

| Design choice | Why |
|---|---|
| Alternating residues | Same-sign residues put an anti-resonance between every pair of modes: the notched sound of a small box |
| Flat T60 below 125 Hz, 1/f above | Wood loses a fixed share per cycle (about 2 %), so upper modes cannot ring long |
| Mode strength follows the square root of the decay rate | Ring changes the width of the peaks, not the average level |
| String drive rolls off below 125 Hz; a strike does not | At full strength a mode near 65 Hz put C2's fundamental within 5 dB of its strongest partial, which is the bass-guitar sound again |
| Strike fades 1.5 dB per semitone above C6 | Top notes die in a fraction of a second, so a full strike boomed under them. The old build did too: `key_scan.py` turns Knock off, which hid it. A#7 fell from -4 to -29 dB re. the note |
| Strike independent of the Knock and Hammer Noise controls | Action noises are off by default, and the ring of the case is not a noise |

Result against the Model D: attack 125-400 Hz within 2 dB (from up to -7), sustain at 99 and 125 Hz
-16 and -7 dB (from -22 and -15). Against the recordings 198 Hz in the attack went from -6 to about
-2 dB, while 125 Hz in the sustain went from +2.6 to +5 dB, slightly past them. The highs moved 1-2 dB
relative to the total. A#2 is the key that gains most, about 3 dB more than the median, because a
mode sits near its fundamental; `voice_keys.py` evens out its level but not its colour.

Below 80 Hz the sustain figures stay some 25 dB low. As noted above that figure is relative to the
note's total, and the upper partials of real pianos die faster, so more case is not the fix.

Two controls had to be built differently from their first version:

- **Power** scales the bridge admittance and the radiated level together. `Coupling` changes only the
  decay, because the modal output does not depend on it, so a livelier board there was never louder.
- **Fullness** lifted notes up to 7 dB at first: the lift falls where most notes sit, while the
  impulse response is normalised over its whole band. It now uses 6 dB of lift and a level offset.
  C2 and a C major chord stay within 1 dB across the range; C5 gains up to 4 dB at the top end.

### The bass hammers ("sounds like a wound guitar string")

Listening feedback: below middle C the piano sounded like the metal bass string of a classical
guitar. Note envelopes matched, so the cause was in the character of the sound. Against the Model D
in the first 100 ms, A0-F#1 lacked up to 23 dB at 1.6-3.2 kHz and 7-9 dB of energy between the
partials, with a 15 dB cliff between F#1 and A1. A smooth, purely harmonic bass with no clang is a
fair description of a wound guitar string.

The per-key hammer fit caused it. It targets a contact time, but on the heavy bass strings returning
waves disturb what it measures: fitted stiffness fell about 28x over one octave and contact time
jumped between 2.9 and 6.4 ms from key to key. Those hammers were pads. Tuning contact times cannot
fix this, because the fit is bistable: 2.9 ms left C1 at -14 dB and 2.6 ms sent it to +23 dB.

| Change | Result |
|---|---|
| Below A2 the felt follows a gentle trend (`kBassFeltSlope`) instead of the fit | Bands A0-C2 within about 7 dB of the Model D, from -23 dB. The cliff is gone, and a test guards it |
| More high-frequency loss below F#1 (`kLossB3`) | The 1.5-5 kHz band of A0-D#1 falls 12-13 dB in 1.5 s, from 7 dB. References 12-19 dB |

Tried and rejected: the Phantom control has no effect in this band even at maximum, and lowering
the admittance corner to 1 kHz moved the 500-1500 Hz decay by less than 1 dB.

### Stereo image ("a ship's horn, with the mids notched out")

Listening feedback: the low octaves sounded hollow and notched next to Pianoteq's big sound. Note
movement matched (partial wobble 0.17 against 0.15 dB at C1), and the average spectrum over C1-C4
is within about 5 dB of the Model D. The fault was between the channels: at 100-400 Hz the left/right
correlation was -0.4 to -0.8, against +0.5 to +0.8 on the Model D, and above 1.6 kHz it was +0.6
against about 0. The stereo model was upside down, narrow on top and cancelling at the bottom.

Each mode had one correlation at all frequencies and random signs, and the direct path was identical
in both channels. Now modes share a sign below about 700 Hz and differ only in level, because even a
few flipped modes cancel when a low note is one partial beside one mode. Above that they become
independent, and the right channel's direct highs pass through all-pass stages. Correlation is
+0.3 to +0.9 at 100-400 Hz.

`voice_keys.py`, `key_scan.py` and `preset_levels.py` now measure both channels. They used a mono
sum, which cancels whatever differs between the channels, so a properly diffuse treble read about
3 dB quiet and dark, and the voicing moved to compensate.

Tried and rejected: more of the direct path (no effect on the notches), and lower radiation and
modal-fade corners. A low chord looked 9 dB short at 60-200 Hz against Pianoteq's Classical preset,
but the all-key average did not show it, so that was where the chord's few partials landed.

**Still open:**
- Fundamentals of A0-F#1 remain 10-15 dB above the references, which a steeper filter would fix only
  by hurting A1-D#2.
- Upper partials of C2 fall 25-35 dB in the first 2.5 s on the real pianos, against 11 dB here and
  8-13 dB on the Model D. The references disagree, and we match the one the player compares with,
  so this was left alone on purpose. Moving towards the recordings would move away from Pianoteq.
- Single partials have holes on some keys, such as p3 of F#2 and A3 (-20 to -27 dB).

## Two-way string coupling

Sounding strings are driven by the bridge motion of all the other sounding strings, using the
previous 64-sample block. Each mode's drive weight is `4 σ_b (uᵀv)²`, consistent with the
sympathetic resonators. Coupling runs in *physical* units: each key's loudness trim is removed
before summing and re-applied at the receiver. The first version summed the trimmed outputs,
which let heavily trimmed treble keys over-drive the bass. It went unstable at maximum coupling
(growth, then NaN) and was fixed before release. A test now requires an 18-note fortissimo
pedalled cluster at maximum coupling to decay monotonically. Voices end 70 dB below their peak,
after which the sympathetic resonator of the key takes over. The driven SIMD kernel keeps the
recursion two FMAs deep, so coupling costs about 6 % of a core instead of 40 %.

## Current agreement (median over all compared notes)

| Metric | vs. Iowa Steinway B | vs. Salamander Yamaha C5 |
|---|---|---|
| Inharmonicity B | ×1.46 | ×1.35 |
| Stretch, partial 1 | 2.3 ct | 2.0 ct |
| Attack spectral tilt | 3.3 dB/oct | 3.3 dB/oct |
| Partial-1 prompt decay rate | ×1.54 | ×1.87 |

These two real pianos are shorter than a Model D, so their bass strings are stiffer than our
Model-D-fitted curve. That accounts for most of the B difference.

For scale, the two real pianos differ from *each other* by similar or larger amounts: up to
10–20 dB in individual upper partials, and 2× in decay rates. The full tables are in
`calibration_report_iowa.md` and `calibration_report_salamander.md`.

### The bass mid band

From A1 to C3 the 500-1500 Hz band fell 3-6 dB further in 1.5 s than the Model D's, while C4 and
above matched. Moving the admittance corner had not helped (see above), because that shifts every
partial above it. `kBassMidRelief` lowers the admittance only in a one-octave band around 850 Hz, and
only on those keys.

| Key | Before | Now | Model D |
|---|---|---|---|
| A1 | 14.7 | 12.9 | 10.6 |
| C2 | 16.9 | 14.9 | 11.8 |
| F#2 | 14.5 | 11.7 | 12.3 |
| A2 | 15.3 | 12.7 | 13.9 |
| C3 | 20.0 | 15.1 | 13.4 |

Values are dB lost in 1.5 s. The voicing moved by 0.09 dB, and the key scan did not change.

## Comparison with a sampled grand (Noire)

The user's own licensed Native Instruments Noire is a fourth reference, for its Pure and Felt
pianos. It has no command line, so `tools/aurender` plays it through Kontakt as a host would. It
reads nothing from the sample files. The recordings stay in `reference/noire_*/` (gitignored).

```sh
swiftc -O -swift-version 5 tools/aurender/main.swift -o aurender \
    -framework AVFoundation -framework AudioToolbox -framework CoreAudioKit -framework AppKit
./aurender setup --name "Kontakt 8" --state pure.plist    # load the instrument, turn its effects off, save
./aurender render --state pure.plist --out pure_mf.wav --notes 21,...,108 --velocity 76 --hold 8 --gap 3
python3 -P tools/analysis/split_notes.py pure_mf.wav --notes 21,...,108 --dynamic mf --source noire_pure \
    --model "NI Noire Pure (dry effects)" --attribution "Native Instruments Noire" --hold 8 --gap 3
python3 -P tools/analysis/compare.py --source noire_pure --dyn mf --seconds 7 --preset "Midnight Grand"
```

Match the velocities to `VELOCITY` in `compare.py`: pp is MIDI 38, mf 76 and ff 115. An offline
take and a real-time take gave the same levels and onsets on three test notes, so offline is safe.

Noire is recorded with microphones in a room, so it has 15-30 dB more energy between the partials
than the dry engine. Tuning, brightness and attack compare well, and late decay less so.

Findings, model against Noire, at medium velocity unless stated:

| Measure | Result |
|---|---|
| Inharmonicity | Within 15 % from A0 to G#6 |
| Stretch | Within 1.5 cents up to G#5, up to +6 cents around A5-G#6 |
| Prompt decay | About ×1.5 too fast at A2-G#3, ×0.6 too slow at A5-G#6 |
| Felt Piano, A3 and up | 10-15 dB/oct too dark, and 11-20 dB too quiet from A4 |
| A6-C8, pp to ff | The model's level changes about 25 dB more than Noire's |

`Midnight Grand` and `Midnight Felt` are the patches fitted to this. Medians over 16 keys, as
level relative to the patch's own median, and centroid as a ratio to Noire:

| Patch | Dynamic | A0-G#2 | A2-G#4 | A4-G#6 |
|---|---|---|---|---|
| Midnight Grand | pp | -2.1 dB, ×1.33 | -0.4 dB, ×1.05 | -5.3 dB, ×0.87 |
| | mf | -1.8 dB, ×1.10 | -0.7 dB, ×0.98 | -0.8 dB, ×0.97 |
| | ff | -3.4 dB, ×0.77 | -1.5 dB, ×0.80 | +0.4 dB, ×0.86 |
| Midnight Felt | pp | +3.0 dB, ×0.73 | +1.1 dB, ×0.75 | -3.2 dB, ×0.79 |
| | mf | +1.3 dB, ×1.24 | +1.5 dB, ×1.01 | -1.3 dB, ×0.91 |
| | ff | +0.7 dB, ×0.87 | +0.8 dB, ×0.94 | +0.0 dB, ×1.09 |

Not reachable from a patch, and left open:

- **The top octaves.** A6-C8 is still about 15-19 dB too quiet at pp and 11 dB too loud at ff. No
  control acts on that register's velocity response alone. Noire's room may raise its quiet top
  notes, so check by ear before changing the engine.
- **The felt treble's attack.** It is still 8-14 dB/oct steeper than Noire's at pp and mf, though
  its overall brightness is close.
- **Velocity and tone in the bass.** The grand's bass is too bright at pp and too dark at ff, and
  Hardening barely changes that.
- **Register-specific decay.** Sustain acts on every key, so the fast A2-G#3 stays.

## The classical guitar

The guitar's starting values come from the published acoustics: an air mode near 100 Hz, the top's
main mode near 200 Hz, and nylon's rising loss with frequency. They were then checked against a
sampled nylon guitar (the General MIDI set built into macOS, through `tools/aurender`, program 24),
one take on each of eight notes from E2 to E5. That is a modest reference, and a better one should
replace it when a guitar library is available.

| Note | Fall by 2 s, reference | Fall by 2 s, model | Centroid, reference | Centroid, model |
|---|---|---|---|---|
| E2 | 19.3 dB | 20.9 dB | 112 Hz | 145 Hz |
| D3 | 18.9 dB | 20.0 dB | 215 Hz | 238 Hz |
| E4 | 20.2 dB | 20.7 dB | 479 Hz | 546 Hz |
| E5 | 26.7 dB | 25.3 dB | 937 Hz | 814 Hz |

The first version sent the bridge force straight to the output above 1.4 kHz, which the user heard
as a piezo pickup. That is what a piezo reads. A microphone hears the top instead, and the top
breaks up into many regions, so each ear gets a different mix. A dense bank of resonances with
unrelated left and right gains now does that, and the Mic control still reaches the piezo sound.
Energy by band stays within about 2 dB of the reference up to 3 kHz. From 3 to 6 kHz it is 7 dB
lower, which is deliberate: the reference is a bright sample, and a softer top is what took the
piezo quack away.

The user then heard the bass strings as "spring and piezo", with too little wood. Wound strings now
lose their upper partials faster and have a softer contact, the body's resonances below 700 Hz are
twice as strong and broader, and each pluck knocks the top harder. In the first quarter second, the
share of a bass note above 800 Hz fell from -18 to about -26 dB, against -19 to -23 on the reference,
so the bass is now a little darker than the reference by choice. In the tail the reference is a
looped sample and is no guide.

## The basses

Fitted to the General MIDI acoustic and finger basses, played through `tools/aurender --program 32`
and `33`, on A1, C2, E2 and A2. These are ordinary samples, so they set a direction and not a target.
Band energy in dB of the note's total:

| | 30-80 | 80-200 | 200-500 | 500-1k | 1-2k | 2-4k |
|---|---|---|---|---|---|---|
| Reference acoustic bass | -20 | -4 | -12 | -26 | -47 | -48 |
| First double bass | -22 | -5 | -26 | -59 | -77 | -88 |
| Double bass now | -27 | -4 | -17 | -31 | -57 | -90 |
| Reference finger bass | -23 | -3 | -11 | -36 | -47 | -47 |
| Electric bass now | -32 | -3 | -14 | -23 | -35 | -67 |

The first double bass was what theory suggested: heavy strings losing their upper partials fast. It
was 30 dB too dark above 500 Hz and fell 20 dB in 1.2 s, against more than 2.5 s in the reference. The
real string keeps far more. The top two octaves stay low on purpose, because in the samples they are
mostly hiss. The electric bass is left brighter than the reference from 500 Hz to 2 kHz, which is
where a finger bass speaks through a band.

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
- The Modal instrument's decay times and amplitudes are typical values, not fits to recordings.
  Its bar ratios are the standard published ones.

## Patches and the wooden box

The case was fitted on a concert grand, and on 2026-11-06 every preset still used that fit. Quieter
or shorter strings let it dominate. With the case on against off, C2 and C3 rose 7-9 dB on Parlour
and Practice Upright and 3.5-6 dB on harpsichords, and felt pianos had a low ring only 2.4 dB below
C6.

Two changes fixed this. A strike now shakes the case less for a pluck, and for felt softer than the
default above C4. That second rule is a balance rule, not a measurement. Only softer felt counts, so
the fitted grand stays where it was. Each family then got its own Case and Fullness values.

Now, with the case on against off, uprights and harpsichords move C2 and C3 by about 2 dB or less,
and the low ring under C6 is about 15 dB below the note or better. The grands are unchanged.

## The hammer at fortissimo in the treble

Until 2026-11-10 the hammer simulation took the string's velocity for the felt's damping term from
the step before. That closes a loop of gain α·K·cᵖ/2Z through one step of delay. At fortissimo
from about C6 up the gain passed 1 and the force flipped between zero and two or three times its
value at every step. The pulse came out jagged, the top octave reached the limiter on a single
forte note, and with a hard, heavy hammer one key could be 13 dB louder than its neighbours. The
term is linear in the force, so it is now solved in the same step (`HammerSimulator::run`).

Against both reference sets (`compare.py`, before and after):

- Mezzo-forte and softer are unchanged on every key (under 0.1 dB, residual 40 dB or more below
  the note), so the felt fit, which runs at 2 m/s, moved by under 0.1 % and `voice_keys.py` finds
  nothing to regulate (largest error 0.1 dB).
- Fortissimo below C6 is unchanged.
- Fortissimo from A6 up is quieter and darker, and closer to the recordings. Level of the model
  against Iowa, in dB: A6 +15.0 before and +11.3 after, C7 +4.2 and +1.8, C8 +29.5 and +20.5.
  Against Salamander: A6 +8.1 and +4.0, C8 +14.1 and +8.8, and C7 from +4.2 to -3.8. Attack tilt
  at C7 against Iowa's -33.7 dB/octave went from -20.5 to -27.4.
- C6 at Salamander's loudest layer is 1.3 dB further below the recording than it was.

The top octave still rises steeply with velocity. That is the model itself now, and is the next
thing to look at there.

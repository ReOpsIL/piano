# Roadmap

The agreed plan for the next stage of Hammerklavier. Work through it top-down: an item is done
when its code, tests and docs are in and `hk_tests` is green. Tick it here in the same change.

The user's setup shapes the design: a Kawai ES120 with one on/off pedal and no wheels. That pedal
stays on sustain, so live control comes from the app (mouse, trackpad, Mac keys).

Out of scope, by decision: the per-note editor, recorded ambient sounds, sample playback and
SoundFont loading. MP3 is replaced by AAC (`.m4a`): Core Audio cannot encode MP3, AAC needs no
dependency and sounds better at the same bitrate.

## P0: layer engine

- [x] **Named parts.** Four parts with fixed roles: Main and Coupled stack, Lower sits on a split,
      Pedal plays the bass. Each has its own preset and parameters, plus level, pan, transpose,
      key range and velocity range. Room and Output stay shared.
- [x] **Effects rack.** Phaser, chorus and echo available on every part, not only electric pianos.
- [x] **Seamless changes.** Changing a patch keeps sounding notes and effect tails ringing.
- [x] **Single-part safety.** A one-part patch renders as it did before layers (test guarded).
- [x] **Layered benchmark.** A heavy layered scenario in `hk_bench`; new budgets in `CLAUDE.md`.

Budgets are in `CLAUDE.md`. Measured 2026-11-05 on an M2 Pro: one instrument 18 %, the heaviest
patch 43 % (worst callback typically 55-75 % of its deadline), four idle parts 4.5 %. The 69 % spike did not recur in
ten runs. Other work on the machine pre-empts hk_bench: with another build running, even the old
engine reached 200 % on callbacks with no events, while p50 stayed the same.

## P1: control and capture

- [x] **Morph strip.** On-screen slider in the pedal row: Main, both, Coupled. Lower and Pedal are
      unaffected. Mouse drag, trackpad scroll, `M` glides, `,` and `.` nudge. Sent as MIDI CC 16,
      so recordings capture it and a hardware controller can drive it later.
- [x] **Advanced panel.** A per-card toggle revealing strings per note by register, polarisation,
      bridge and soundboard settings. Expose values that are clearly audible, not all 50
      calibration constants. Defaults must not change the calibrated sound.
- [x] **Master EQ.** Three bands, alongside Tone.
- [x] **Temperaments.** Historical preset tunings. No per-note editing.
- [x] **Recording.** WAV (32-bit float) and AAC of the final output, written off the audio thread;
      AAC is converted when recording stops. Standard MIDI files of the performance, saved with
      the patch.
- [x] **MIDI playback.** Play and stop for a recorded take, on its own patch or any other.
- [x] **Chord display.** Large type above the keyboard, computed in Swift from the held keys.
      Triads to 13ths, altered notes, inversions as slash chords, two-note intervals. The bass note
      resolves ambiguity (`C6` or `Am7`). The last chord stays, then dims.
- [x] **Synthesizer.** A new instrument: oscillators, filter, envelopes, LFOs, unison.

## P2: sound sources and library

- [x] **Ambient sounds.** Generated in real time: rain, wind, ocean, room tone, vinyl. Plays with
      no keys held.
- [x] **Particles.** Granular sound engine: density, grain size, pitch spread, shimmer. Sound only.
- [x] **Organ types.** Transistor and pipe organs alongside the tonewheel.
- [x] **Layered library.** About 25 patches, new categories, and pads, strings, brass, choir and
      bass from the synth. Levels within ±3 dB (`preset_levels.py`).

## P3: string layouts

- [x] **Harpsichord string counts.** One string per register, not a grand's 1/2/3 layout.
- [x] **Aliquot mode.** Optional fourth string an octave up on the treble keys. It is not struck
      and not part of the coupled unison, as on the real instruments, so the 3-string solver stays.

# Roadmap

The agreed plan for the next stage of Hammerklavier. Work through it top-down: an item is done
when its code, tests and docs are in and `hk_tests` is green. Tick it here in the same change.

## Direction

Decided with the user on 2026-11-06.

**Hammerklavier is an instrument for playing live.** You pick a patch and play. You can change a
patch and save it, but you should never have to.

It is not a DAW and not a sound-design workstation. Tracks, piano rolls, modulation matrices,
wavetable editors and deep granular engines stay out until the user asks for them. That does not
freeze the engines: the synth and Particles keep improving, within these rules.

A new feature belongs here if it passes all three:

1. **It works from a patch.** A player gets the benefit by choosing a sound, with nothing to set up.
2. **It is a control, not a system.** A knob, a switch or a small card, with a name a player knows.
   Routing is fixed. Rarely used settings go behind Advanced.
3. **It helps on stage.** It needs no wheels, no second pedal and no menu diving mid-song. The
   setup is an ES120 with one on/off pedal.

**Order of work: functions first, then patches in bulk.** Patches are stored as overrides, so they
depend on what the engine can do, and every physics change means re-checking them. So:

1. Finish what patches rely on: the synth voice features (done), macros, and the arpeggiator.
2. Make a large library usable live: favourites, faster search and set lists, before it grows.
3. Add the small new instruments: mallets, then plucked strings.
4. Then grow the library, category by category, listening to each sound.

The user's setup shapes the design: a Kawai ES120 with one on/off pedal and no wheels. That pedal
stays on sustain, so live control comes from the app (mouse, trackpad, Mac keys).

Out of scope, by decision: the per-note editor, recorded ambient sounds, sample playback and
SoundFont loading. MP3 is replaced by AAC (`.m4a`): Core Audio cannot encode MP3, AAC needs no
dependency and sounds better at the same bitrate.

Audit every control with `scripts/audit_controls.sh` after adding or rewiring parameters.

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

# Next stage

Proposed 2026-11-05, for the user to reorder. Everything above is done. Sizes: S a day or less of
work, M a few days, L a week or more.

## Polish first

- [x] **C2 fundamental.** Fixed with the radiation filter and a new case resonance. See "Bass
      fundamentals and the case" in `CALIBRATION.md`, which lists what is still open.
- [x] **Deep bass brightness.** The fit had made the bass hammers 28x too soft over an octave. See
      "The bass hammers" in `CALIBRATION.md`.
- [ ] **Bass mid band.** 500-1500 Hz dies too fast from A1 to C3. (M)
- [ ] **Bass prompt decay.** C2's upper partials fall 25-35 dB in 2.5 s on the real pianos against
      11 dB here. Possibly the larger part of what still separates the bass from theirs. (M)
- [ ] **Small gaps.** Morph glide time has no control. The modified dot ignores parts. Parts that
      are off and the take formats are forgotten at quit. (S)
- [ ] **Audit depth.** `scripts/audit_controls.sh` proves each control changes the sound, not that
      it does so in the right direction across the range, or live while a note is held. (M)

## P1: finding sounds

The library now has 171 patches. Do these before it grows.

- [ ] **Favourites and faster search.** Mark patches, filter the list by them, and reach a sound
      from the Mac keyboard without the mouse. (S)
- [ ] **Patch levels by ear.** `preset_levels.py` holds a chord for 2 s, which misjudges patches
      that fade fast, and Mono patches when a chord plays one note. Measure each with a fitting
      phrase, and listen through both new synth categories. (S)

## P1: playing tools

Built for one on/off pedal and no wheels, so they do the work a keyboardist's hands cannot.

- [ ] **Set lists.** An ordered list of patches for a gig, stepped from the Mac keyboard. (S)
- [ ] **Arpeggiator and strum.** Per part, in time. Turns a held chord into movement, and pairs
      well with Particles and pads. (M)
- [ ] **Looper.** Record a phrase, keep playing over it, overdub on other parts. Builds directly
      on capture and playback. (M)
- [ ] **Macros.** Four on-screen controls per patch, each moving several parameters at once, as
      Morph does for the balance. The foundation of a modulation system. (M)

## P1: new instruments from the modal engine

The string model already does this physics, so these are mostly new mode tables and exciters.

- [ ] **Mallets and bells.** Vibraphone, marimba, celesta, glockenspiel, kalimba. (M)
- [ ] **Plucked strings.** Clavinet, harp, dulcimer, cimbalom. (M)

## P2: deeper sound

- [x] **Body page.** Scale, Soundboard and Case cards. String length, board size and box size are
  independent of Piano Size. New Power and Fullness controls. The case rings with the strings
  (`CaseBody`). Action noises are off by default.
- [ ] **Microphones.** Listening position and mic distance on the acoustic pianos: close and bright,
      or from the hall. The most useful control Pianoteq has that we do not. (L)
- [ ] **Particles from real sound.** Grains taken from a live part instead of tables: freeze the
      piano's last chord into a cloud. The most distinctive thing on this list. (L)
- [ ] **Reverb types.** Plate, spring and chamber beside the current room, with a send per part. (M)
- [ ] **Master chain.** Compressor and tape saturation, and an EQ per part. (M)

- [x] **Synth voice features.** Concepts from the classic polysynths, as fixed routing with no
  matrix. Pulse width, sync, Poly Mod (envelope and Osc 2, to pitch, width or filter), 2-pole,
  4-pole, band, high and notch filters, Drive, Vintage, Pan Spread, Mono and Legato with Glide, LFO
  shapes with Delay. Delay replaces the mod wheel the ES120 does not have.
- [x] **Patches for each family.** Uprights, felt, harpsichords and fortepiano have their own Body
  settings. New Poly Synths and Bass & Leads categories, and six new layers and splits.

## P2: workflow

- [ ] **Compare and undo.** A/B between two versions of a sound, undo for knob changes, and a
      Randomise that stays musical. (M)
- [ ] **Practice tools.** Metronome, tempo control and section looping for MIDI playback. (M)

## P3: reach

- [ ] **Plugin.** An Audio Unit, so it runs inside Logic and other hosts. The largest item here, and
      the one that most widens who can use it. (L)
- [ ] **MPE.** Per-note expression, for controllers that have it. (M)
- [ ] **Multi-core parts.** Render parts on several real-time threads, if layered patches ever need
      more than one core. Not needed at 43 %. (L)

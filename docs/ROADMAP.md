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
   Routing is fixed. Rarely used settings go behind Advanced. The one exception, agreed on
   2026-11-07: the macro sliders, which the player may connect to knobs on the same page. They
   stay four per page, knobs only, with no LFOs or other sources, and come with a Default set so
   they work with nothing set up.
3. **It helps on stage.** It needs no wheels, no second pedal and no menu diving mid-song. The
   setup is an ES120 with one on/off pedal.

The second exception, tried from 2026-11-08 and made permanent on 2026-11-09: **Dream**, music that plays itself for listening
or sleep. Like the band it is a player and not a sequencer: a mood, a key, a density and a timer,
and nothing else to set. It plays on the band's parts, so the keyboard stays the player's.

The third exception, agreed on 2026-11-09: **the assistant**, a chat inside the app that designs
sounds, sets up the band and Dream, and later writes songs, through OpenRouter with the player's own
key. It writes data the engine already plays (patches, charts, settings) and goes through the same
calls as the controls, so everything it does can be undone. It prepares music and stays out of
performing. Plan: `docs/ai-next-steps.md`.

The fourth exception, agreed on 2026-11-22: **voicing**, a piano technician's panel for the acoustic
pianos. A key's level, brightness, hammer, tuning, unison, sustain, bridge coupling, aftersound,
phantom partials and damper can each be moved on its own, and the change blends into its neighbours
over a reach the player sets. It is a calibration tool, not a playing control: it lives in its own
panel (⌥⌘V, or the sliders button beside Undo), it is saved with the patch, and a patch never needs it.

- [ ] **Assistant (built 2026-11-09, to be tried with a real key).** A drawer (⌘K or the sparkles in
      the header) where the player asks for sounds, splits, the band or Dream. Through OpenRouter with
      the player's key (from `OPENROUTER_API_KEY` or the Keychain), Claude Opus by default, any
      model that uses tools on offer. Twelve tools: read the setup and knobs, set knobs, search and
      load presets, set parts, audition (an offline render, measured), play a preview, save (asks
      first), set the band and Dream, start and stop them. Undo takes a whole request back. Not yet:
      the Song document and timeline (phase 4 of the plan).
- [ ] **Arranged takes (built 2026-11-10, to be tried with a real key).** Attach music to the chat
      (drop, paperclip or paste: a picture or screenshot of a score, a PDF, a text chart, MusicXML
      or MIDI) and the assistant makes a take of it: transcribed from pictures by the model, read
      exactly from MusicXML and MIDI. Each track plays on its own part and sound, and the take
      shows as a score. Changes are exact operations: key and mode, tempo, swing, half or double
      time, one hand, melody only, simplify (three levels), some bars, and accompaniment from the
      chord symbols (block, shell, rootless, ballad, stride, bossa, arpeggio, walking bass). Saved
      in Takes or exported as a MIDI file from the take card. Not yet: repeats and endings in
      MusicXML are played once as written; reading a dense piano score from a picture is the
      model's best effort, so check it on the score.
- [ ] **Voicing (built 2026-11-22, to be tried by ear).** Pick a key (or play it), move any of 16
      quantities at that key, and the keys within the reach follow, less the further they are. Each
      quantity's curve over the 88 keys can be dragged by its peaks and dips, smoothed or flattened, and
      the panel shows what the key is physically (pitch, B, strings, hammer contact, decay times).
      Saved in the patch, with undo and a bypass to compare. Its Calibration page holds the model's own
      constants, 20 of them, for every key at once (hammer speeds, felt damping, wave return, treble
      voicing, key trims, tension, sideways vibration, phantom partials, damper and bridge
      corners, the soundboard's modes and radiation, frame shake): parameters in four
      groups no sound page shows, each defaulting to its fitted value. Not yet: the assistant cannot
      voice keys, Compare with the saved patch leaves the key voicing as edited, and no factory preset
      is voiced.
- [x] **Fretboard (2026-11-10).** An optional guitar or bass neck above the pedals: Solo Line lights
      the notes held at a playable fingering, with a playing take's next notes, and Chords shows the
      chord held as a grip, in the band guitarist's shapes. Seven tunings, left-handed, off by default.
- [ ] **Button accordion keypad (built 2026-11-16, to be tried).** The piano keys can give way to
      the treble buttons of a button accordion, played from the Mac's letter rows (each button shows
      its key): C-system or B-system (bayan) with 3 or 5 rows, or a diatonic G/C melodeon whose
      bellows the space bar pulls. The Keypad switch in the pedal row or View > Keypad; off by default.
      Not yet: the bass side (Stradella), and a melodeon's accidental buttons.

**Order of work: functions first, then patches in bulk.** Patches are stored as overrides, so they
depend on what the engine can do, and every physics change means re-checking them. Real-time
reliability comes before everything: a click or a late note cannot be taken back on stage. Stages 0
to 5 below follow that order. What remains of them is listening.

The user's setup shapes the design: a Kawai ES120 with one on/off pedal and no wheels. That pedal
stays on sustain, so live control comes from the app (mouse, trackpad, Mac keys).

Out of scope, by decision: the per-note editor, recorded ambient sounds, sample playback, SoundFont
loading and an Audio Unit plugin (it stays a standalone app). MP3 is replaced by AAC (`.m4a`): Core Audio cannot encode MP3, AAC needs no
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

# Stage 0: real time

Done 2026-11-06. A click or a late note is the worst thing a live instrument can do.

- [x] **Click counter.** Missed deadlines and device overloads are counted and shown.
- [x] **CPU meter.** Average, slowest recent callback and clicks, in the header. Click it for details.
- [x] **Real measurements.** `hk_bench realtime` is a true audio thread, and `HK_STRESS` runs the app.
- [x] **Response setting.** 128 frames is the default, with 256 and 512 on the meter's panel.
- [x] **Multi-core parts.** `RenderWorkers`, bit-identical to one thread.
- [x] **Load guard.** Fades the quietest voices near a deadline.
- [x] **Stress test.** `scripts/stress_realtime.sh`.

Measured 2026-11-06 on the finished library, on a true audio thread with the heaviest patch: no
missed deadlines at 128 or 256 frames, worst callback 67 % and 57 % with two helpers, and none at
twice the load (87 %). The app on a real device took 26-35 % at worst, with no clicks.

# Stage 1: ready for the stage

Done 2026-11-06, apart from listening, which needs you.

- [ ] **Listening pass.** Play the new Poly Synths, Bass & Leads and per-family piano patches.
- [x] **Level check.** Gated, and Bass & Leads play a line instead of a chord.
- [x] **Stage safety.** All Notes Off (⌘.), audio retries if the device vanishes, and macro and take
      settings restored at launch.
- [x] **Favourites and search.** Already there. Arrow keys now step favourites when no set is open.
- [x] **Set lists.** Songs and patches in order, stepped by arrow keys, a learned MIDI note or
      controller, or two quick pedal taps if you turn that on.
- [x] **Stage view.** ⇧⌘S: patch, next patch and chord in large type.
- [x] **Macros.** Four sliders on each sound page, above its cards, and all of them on the stage
      view. The player connects a slider to knobs on its page by dragging, renames it, and saves
      the sliders of an instrument as a named set (2026-11-07).

# Stage 2: a one-player band

Done 2026-11-06.

- [x] **Shared tempo.** One clock for the patch, set by tapping (`\\`).
- [x] **Arpeggiator and strum.** Per part, saved in patches, on the shared grid (`Performer`).
- [x] **Chord Follow.** A held chord plays its root in the bass, on the audio thread, so it cannot
      lag. It can feed the arpeggiator: a left hand becomes a walking bass.
- [x] **Looper.** Records notes per part (`Looper`). Tab arms, closes, overdubs; Shift-Tab stops.

# Stage 3: new sounds

Done 2026-11-06.

- [x] **Mallets and plucked strings.** One modal instrument with eleven types, because both are
      struck once and then ring: vibes, marimba, xylophone, glockenspiel, celesta, kalimba,
      tubular bell, harp, clavinet, dulcimer, cimbalom.
- [x] **Live Freeze.** Particles reads grains from what the other parts just played. ` freezes it.

# Stage 4: deeper sound

Done 2026-11-06, apart from the test by ear against Pianoteq.

- [x] **Bass decay.** The 500-1500 Hz band of A1-C3 now fades within 2-3 dB of the Model D, from
      3-6 dB. See "The bass mid band" in `CALIBRATION.md`, which explains why C2's upper partials
      were left alone.
- [x] **Microphones.** Distance and angle on the Body page, cheap enough for every piano part.
- [x] **Reverb types.** Room, Plate, Chamber and Spring, and a Room Send per part.
- [x] **Master chain.** Compressor, tape saturation, and a three-band EQ per part.

# Stage 5: the full library

Done 2026-11-06, apart from listening, which needs you.

- [x] **Library growth.** 565 patches in 20 categories. Each recipe is written by hand around a
      musical idea, with Reed Synths (folk and jazz registers; first called Accordions) and Style Sets (ballad, gospel, 80s
      pop, film, jazz) as new categories.
- [x] **Automatic review.** `tools/analysis/library_check.py` catches silence, clipping, offset,
      stuck tails, slow speaking and near-identical patches.
- [ ] **Category reviews by ear.** Play through and keep, repair or remove. Macros work on every
      patch already, because they are offsets from it.

# Stage 6: guitars and the backing band

Decided with the user on 2026-11-06. Guitars are modelled, not sampled, and named by kind rather
than by maker. They are mainly for backing tracks in jazz and blues, played by an automatic engine
from chord progressions, with the keyboard at most giving a simple left hand.

- [x] **Guitar engine.** Six strings, each sounding one note, with two polarisations, a wooden body
      and open strings in sympathy (`GuitarInstrument`). Fitted against a sampled nylon guitar.
- [x] **Spanish classical.** Cedar and spruce tops, in the new Guitars category.
- [x] **Steel acoustics.** Dreadnought and Grand Auditorium.
- [x] **Electric guitars.** Archtop, single-coil and humbucker, with pickups, a cabinet and Drive.
- [x] **Bass guitars.** Fingered, flatwound, picked and direct (`Electric Bass` type, magnetic pickup
      and a cabinet). Still to come: slapped and fretless, which need techniques the model lacks.
- [x] **Double bass.** Pizzicato for jazz, with a body of its own (`Double Bass` type).
- [x] **Backing engine.** `engine/src/band/`: 38 styles with strum, pluck and picking patterns, a
      walking bass, a drummer and a pianist, on parts of their own and in any key. You choose a style
      and chords, with no tracks or piano rolls. A left hand can steer it.
- [x] **Drums.** `DrumKit`, a modelled kit, brushes and hand percussion, in six kits.
- [x] **Chart library.** 76 charts with search, and My Charts for the player's own, with text import.
- [x] **Practice.** Mute a player, go round marked bars, count-in, a set number of choruses, a tempo
      that climbs and keys that move.
- [x] **Band vs Keys.** One balance between the band and the keyboard parts, kept out of the patches.
- [x] **Chord on keys.** The band's chord lit on the keyboard, root strongest, and optionally its scale.
- [x] **The band in takes.** The audio is the final output; the MIDI file has the band in its own track.
- [ ] **More of the band.** Done 2026-11-11: a band memory in set lists (Remember the Band on a
      song keeps its style, chart, key, tempo and sounds, and going to the song sets them up again),
      and an intro and a tag (Intro: Last 4 Bars; Ending: Tag, the last four bars twice more before
      the last chord), off by default, kept out of lessons, marked bars and charts under eight
      bars. Still to come: endings that differ by style, playing a take's band track back on the
      band, slapped and fretless bass.
- [ ] **Import of other chart formats**, if a documented one is worth the work. Whatever is added, the
      charts stay the player's own and are never shipped: see the rule below.
- **Content rule.** Decided with the user on 2026-11-07. Ship only generic forms, traditional tunes
  and works out of copyright worldwide. Nothing from any song book, and no in-copyright titles.
- [ ] **Fit with reference libraries.** If a guitar library is added to Kontakt, record it with
      `tools/aurender` and fit the guitars to it, as with the pianos.

# Next stage

Proposed 2026-11-05, for the user to reorder. Everything above is done. Sizes: S a day or less of
work, M a few days, L a week or more.

## Polish first

- [x] **C2 fundamental.** Fixed with the radiation filter and a new case resonance. See "Bass
      fundamentals and the case" in `CALIBRATION.md`, which lists what is still open.
- [x] **Deep bass brightness.** The fit had made the bass hammers 28x too soft over an octave. See
      "The bass hammers" in `CALIBRATION.md`.
- [x] **Layout and graphics.** A fixed window frame, cards that pack, the Band page in cards, a
      screenshot harness, and a list of small defects. Steps and open questions in `UI_PLAN.md`. (L)
- [x] **Small gaps.** Morph's glide time is in the strip's context menu; every part card shows its
      own modified dot; a part that is off keeps its sound through a quit and a device change. (S)
- [ ] **Audit depth.** `scripts/audit_controls.sh` proves each control changes the sound, not that
      it does so in the right direction across the range, or live while a note is held. (M)

## P2: deeper sound

- [x] **Body page.** Scale, Soundboard and Case cards. String length, board size and box size are
  independent of Piano Size. New Power and Fullness controls. The case rings with the strings
  (`CaseBody`). Action noises are off by default.

- [x] **Synth voice features.** Concepts from the classic polysynths, as fixed routing with no
  matrix. Pulse width, sync, Poly Mod (envelope and Osc 2, to pitch, width or filter), 2-pole,
  4-pole, band, high and notch filters, Drive, Vintage, Pan Spread, Mono and Legato with Glide, LFO
  shapes with Delay. Delay replaces the mod wheel the ES120 does not have.
- [x] **Patches for each family.** Uprights, felt, harpsichords and fortepiano have their own Body
  settings. New Poly Synths and Bass & Leads categories, and six new layers and splits.

## P2: workflow

- [x] **Hearing a sound.** A few notes when a sound is chosen, in the library or by scrolling over
      its name in the header. Off for a gig with one switch, and silent while recording or looping.
- [x] **Dice.** Rolls many controls from the saved patch, within limits (`SoundRandomizer`), with a
      step back.
- [x] **More ambience.** Seventeen new scenes, and Detail, Key, Low Cut, Drift, Swell and Follow,
      with fourteen patches that use them.
- [x] **Fitted to a sampled grand.** Midnight Grand and Midnight Felt. See "Comparison with a
      sampled grand" in `CALIBRATION.md`, which lists what a patch could not reach.
- [x] **Demos.** A button that plays seven recorded pieces made from the instrument's own patches.
- [x] **Dream (permanent since 2026-11-09, after a trial from 2026-11-08).** Slow music that plays itself, on the band's parts
      (`engine/src/band/Dream`, a tab of its own beside Band). Eno-style phrase loops of
      lengths that never line up, over a pad that rests on a chord for half a minute, with the
      mood's own room and surroundings.
  - [x] Seven moods: Sleep, Drift, Night, Ocean, Morning, Cathedral, Deep Space.
  - [x] Seven more (2026-11-12): Snowfall, Fireside, Lullaby; for therapy Breathe (the pads swell
        with paced breathing, four seconds in and six out, and the page says when) and Meditation;
        for ringing ears Tinnitus Relief and Tinnitus Sleep (a steady bed of water or rain to blend
        with the ringing, and soft notes on a five-note scale to rest the attention on). They are
        sound for comfort, not treatment. A later step could add notched sound, which needs the
        player's tinnitus pitch.
  - [x] The dream has a room of its own; the keyboard keeps its patch's, so a note let go under the
        pedal no longer rings on for seconds in the mood's hall.
  - [x] Variety: each piece picks its sounds, mode, surroundings and loop lengths from its seed;
        sections every few minutes move the energy, rest the phrases or lift them an octave, and
        wander to a neighbouring key and back; chords take colours and phrases take shapes.
  - [x] Key, Density, a sleep timer that fades out, New Piece, and kept pieces.
  - [x] Tuning (440, 432, or 174 Hz home on F) and binaural beats (delta, theta, alpha).
  - [x] A timeline: the notes fall onto the keys they will sound on, with the chord coming next.
        The engine forecasts 24 s ahead; what it shows solid, it plays (`TestDream` checks).
  - [x] Save to File: 10 minutes to 90 as AAC, ending with the timer's fade, rendered on an engine
        of its own at about fifteen times real time while the dream playing now carries on.
  - [x] Play along: Make Room (its phrases step back while you play), Wait for Me (the chord
        holds), Follow My Chords (a chord of the key you hold becomes its chord), Echo Me (a phrase
        you play comes back in its loops, drawn green), Only Right Notes (a key outside the scale
        plays its nearest neighbour). Each is a switch; none changes a piece left alone.
- [x] **Compare and undo.** Undo and redo for every change to a sound (a knob, a macro, a roll of
      the dice), a gesture to a step, kept for each part, with ⌘Z and beside the page tabs. A/B
      plays the saved patch in place of the edits and back; a change while comparing brings the
      edits back first, and quitting never keeps the comparison. (M)
- [x] **Practice tools.** A metronome on the shared tempo, never in a take; a take recorded with
      it starts on a bar, and plays back in time with it. Playback at 50 to 125 % speed, and a
      section of a take looped round and round. In the transport's metronome popover. (M)
      Not yet: the pedal is not restored at a loop's start when it was down before it.
- [x] **Learn to comp.** A lesson over the band (Learn to Comp on the Band page). Voicings in the
      order they are learnt: Shells, Guide Tones, Three Notes, Rootless, and Triads for the plainer
      styles; rhythms: On the Change, Charleston, Anticipate, Two and Four. Each chord takes the
      voicing that moves least from the one before. The chords fall onto their keys two bars ahead,
      and the next one is lit on the keyboard. Show Me plays them on the band's piano; Your Turn
      marks each chord right, close or wrong, early or late, and counts each time round. The guitar
      steps out while it runs. Stopped, a click on a chord of the chart shows it on the keys, in the
      lesson's voicing (the same walk the lesson plays, `voiceChart`) or as chord marks without one;
      Shift-click marks the bars to go round. (`band/CompLesson`) (M)
      Not yet: Wait for Me (the band holds until you play the chord), and a part mode that voices
      what you hold the same way.
- [x] **Score of a take.** The score switch in the transport shows the take opened as a grand staff
      above the keys, with its chords named, following playback (scroll it when stopped). Its own
      controls practise a passage: click to place a caret on a beat, mark Start and End (or mark
      as it plays), Loop round it, and slow it to ×0.5 or ×0.25, the score with it. Large print for
      a reader with low vision: the Aa menu (or ⌘= / ⌘− / ⌘0 in the View menu) draws it up to three
      times as large, as large as the window fits, and High Contrast draws it white on black, heavier. Only files with a beat to write on: a tempo, and a time signature
      or notes on a sixteenth or triplet grid, as from a sequencer or notation program. Takes
      recorded with the metronome on now keep the click's tempo and meter, so they qualify; a
      free take, or a file with no tempo, says why it cannot be shown and plays as before. Read-
      only: nothing is edited. (`app/Sources/Notation`, `Views/Score/`) (M)
      Not yet: pickup bars, meter changes, more than two voices a staff, and line breaks or pages.
- [x] **Themes.** View ▸ Theme: four dark (Graphite, the original; Midnight; Walnut; Stage Black)
      and three light (Ivory, Paper, Daylight), remembered. The keys, knob caps and drawbars keep
      their own colours in every theme, as hardware would. (`Theme/Theme.swift`) (S)
- [x] **Denser cards.** A knob's value takes its name's place while it is handled, so a card keeps
      no empty row for it, and the card padding and drawbar travel are tighter: a row of knobs is
      about a sixth shorter, which leaves room on the page for more. (S)

## Stage 7: what professional instruments have

Agreed with the user on 2026-11-11, after a comparison with Pianoteq, Nord, MainStage, Gig
Performer and iReal Pro. The listening passes stay with the user, and the library is not cut.

- [x] **Keyboard touch (2026-11-11).** One velocity response for the whole app, set once for the
      player's keyboard and applied before any patch: Light, Normal, Heavy, or Yours, fitted by
      playing six notes softly, six normally and six loudly (their medians land on pp, mf and ff,
      through a curve that never overshoots). Click the MIDI indicator. Hardware keys only, so takes
      record what the sounds heard; the Mac's keys, the screen and the band are left alone.
- [x] **Second keyboard (2026-11-11).** A MIDI channel given to one part (`hk_engine_set_channel_part`):
      a second keyboard on it plays that part across its whole range, and the shared keys stop
      playing it. In the MIDI indicator's panel. Not yet: a take records its notes as the keys'.
- [x] **Pitch bend (2026-11-11).** The wheel bends the synth, organ (the whole generator, as a
      motor would), electric piano, mallets, guitar and Particles, by Bend Range (behind Advanced
      on the Keyboard card, 2 semitones by default). Ringing notes bend with it: a bank of modes
      turns each pole's angle (`dsp/PitchBend.h`), followed over 8 ms so a wheel's steps are not
      heard. The acoustic piano and the drums do not bend. A second keyboard's wheel bends its own
      part. Takes record and play the wheel. With the wheel at rest every patch renders
      bit-identical to before.
- [x] **Steady program changes (2026-11-11).** Program 1 is the first song of the open set list,
      or with no set the first favourite, never a position in the library that moves as it grows.
      Handled in the app (`MIDIEventRouter`), so the header and set follow; a switch in the MIDI
      indicator's panel turns it off. Out of range does nothing.
- [x] **Output device (2026-11-11).** Chosen in the CPU meter's panel, or System Default. Kept by
      its UID: a chosen interface that is unplugged falls back to the default and is taken back as
      soon as it returns (`AudioDevices` watches the list).
- [ ] **Click to headphones.** The metronome on a second pair of outputs when the interface has
      four or more, so the audience never hears it. Needs a render call that keeps the click apart
      and a four-channel graph; waiting for an interface to try it on. (S)
- [x] **Backup (2026-11-11).** File ▸ Back Up Everything… writes one `.hkbackup`: the support
      folder (patches, favourites, set lists, macro sets, My Charts, session, the assistant's chat),
      the takes' MIDI, patch and arrangement files, and the settings a player would miss (kept
      dreams, band, practice, touch, theme). Takes' audio stays in ~/Music; the key stays in the
      Keychain. Restore from Backup… applies it as the app reopens, after keeping what was there in
      the support folder's Backups (`Support/Backup`).
- [ ] **Tempo sync.** Follow MIDI clock, so the band and arpeggiator keep time with a drum machine. (M)

## P3: reach

- [ ] **MPE.** Per-note expression, for controllers that have it. (M)

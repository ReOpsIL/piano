# CLAUDE.md

Guidance for working in this repository. Hammerklavier is a physical-modelling keyboard
instrument made of a C++20 engine with a plain-C API and a SwiftUI macOS front end. The engine
hosts eight instruments: an acoustic piano (grand, upright, fortepiano and harpsichord), an
electric piano (tine or reed), an organ (tonewheel with rotary speaker, transistor or pipe), a
subtractive synthesizer, a granular instrument, a modal instrument for mallets, bells and
plucked strings, modelled guitars and basses, and a modelled drum kit. Four keyboard parts can play
them at once, and a backing band plays on four parts of its own. Presets come from a factory library.

**Current plan:** `docs/ROADMAP.md`. Follow it in priority order and tick items as they land. Its
Direction section says what this instrument is and is not: check a new feature against it first.

## Build, test, run

```sh
scripts/run.sh [--test] [--clean] [--no-launch] [--console]   # build C++ + app, then launch it
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j   # engine, tools, tests
./build/engine/hk_tests [filter]          # test suite (must stay green)
./build/engine/hk_bench                   # real-time performance (watch "worst callback")
./build/engine/hk_bench 48000 - layered   # the same with all four parts playing
./build/engine/hk_bench 48000 - layered band   # and the backing band on top
scripts/stress_realtime.sh                # worst playing on a true audio thread, and at twice the load
./build/engine/hk_render --out x.wav --notes 60:0.7 --info   # offline render + physics diagnostics
./build/engine/hk_render --out d.wav --dream Sleep --length 600 --seed 3   # ten minutes of a dream
./build/engine/hk_render --out l.wav --band "Swing Comp" --chart "AABA Major Form" --lead two --choruses 3 --tag --seed 3   # the band with a soloist
scripts/audit_controls.sh                 # proves every control reaches the engine and changes the sound
scripts/audit_audibility.sh [--presets 4] [--open]  # can a listener hear each control? (build/audibility.html)
scripts/screenshots.sh [DIR]              # every page, one patch per instrument, from a separate muted copy
swift build                               # app + engine via SwiftPM
swift test                                # Swift unit tests (chord naming, set lists, macros, MIDI step, accordion)
swift run -c release Hammerklavier        # launch the app
scripts/run_horizon.sh [--debug] [--console] [--no-launch]   # build build/Horizon.app and open it
scripts/horizon_screenshots.sh [DIR]      # every section of Horizon, from muted copies (build/screenshots/horizon)
scripts/package_horizon.sh 0.1.0          # build/release/Horizon-*.dmg (package_release.sh --product Horizon)
swift test --filter HorizonControlsTests  # every Horizon control, heard in rendered audio
scripts/build_app.sh                      # build/Hammerklavier.app bundle
scripts/package_release.sh 1.0.0          # build/release/*.dmg for itch.io (--pkg, --universal, --push; --help)
scripts/release_hammerklavier.sh 1.0.0    # GitHub release: dmg + .sha256, tag hammerklavier-v1.0.0 (github_release.sh; needs gh)
scripts/release_horizon.sh 0.1.0          # the same for Horizon, tag horizon-v0.1.0 (0.x is a pre-release)
python3 -P tools/analysis/compare.py ...  # calibration vs. reference recordings (docs/CALIBRATION.md)
python3 -P tools/analysis/voice_keys.py   # regenerate per-key loudness table
python3 -P tools/analysis/key_scan.py     # key-to-key consistency (metallic tails, outlier partials)
python3 -P tools/analysis/band_balance.py --max-midi 59  # 1/3-octave balance vs references (e.g. bass)
python3 -P tools/analysis/partial_balance.py [--all]      # each partial's share of the note, bass vs references
python3 -P tools/analysis/key_report.py pt.json --keys    # per-key deviations from a compare.py --json dump
python3 -P tools/analysis/note_compare.py A.wav B.wav --midi 36   # in-depth comparison of one note
python3 -P tools/analysis/fit_admittance.py [--apply]     # refit prompt decay (bridge admittance) to references
# Pianoteq reference (local install): make_note_midi.py -> Pianoteq --headless ... -> split_notes.py
# Plug-in reference (Kontakt library): tools/aurender -> split_notes.py (see docs/CALIBRATION.md)
# (see docs/CALIBRATION.md; reference/pianoteq_ny_d/ is local only)
python3 -P tools/analysis/preset_levels.py  # whole-library loudness check (+-3 dB around the median)
python3 -P tools/analysis/library_check.py  # whole-library review: broken patches and near-twins
```

The engine is built twice, by CMake (`engine/CMakeLists.txt` globs `src/**/*.cpp`) and by
SwiftPM (`Package.swift`, target `PianoEngine`, `sources: ["src"]`). New source *directories*
under `engine/src` are picked up by both. New top-level engine folders must be added to both.

## Architecture (where things live)

- `engine/include/hk_engine.h`: the **only** host-facing API. Plain C, imported into Swift as
  `PianoEngine`. Keep it C-compatible and ABI-stable (append-only enums and structs).
- `engine/src/instruments/`
  - `Instrument.h`: the interface every instrument implements. A new one needs a `hk_instrument`,
    a mask in `Parameters.h`, a case in `Part.cpp`, and a case in `Instrument.swift`.
  - `piano/PianoInstrument`: strikes and plucks, dampers, pedals, two-way string coupling,
    sympathetic resonance, soundboard.
  - `electric/`: `EpVoice` (tine or reed modes, non-linear pickups), `EpAmp` (preamp and
    tremolo stages), `ElectricPiano` (chain plus
    the shared `RotarySpeaker`).
  - `organ/`: `ToneGenerator` (91 wheels, gear-ratio tuning), `ScannerVibrato`,
    `RotarySpeaker`, `TonewheelOrgan` (contacts, click, percussion, leakage, preamp).
  - `synth/`: `SynthVoice` (polyBLEP oscillators, sync, Poly Mod, multimode zero-delay filter,
    envelopes), `Synthesizer` (LFO, voice modes, glide, stealing). Modulation routing is fixed.
  - `particles/`: `Particles` (granular clouds from a fixed grain pool; the Live source reads
    `LiveBuffer`, what the other parts just played, and plays bells when no other part is on).
  - `modal/`: `ModalInstrument` (banks of decaying modes, with a table of models).
  - `drums/`: `DrumKit` (membranes, wires and cymbals, on the General MIDI drum map).
  - `guitar/`: `GuitarInstrument` (six strings placed by fret, two polarisations, a resonant body).
    New guitars and basses are new entries of its Type control, with their own `Tuning` and `BodyShape`.
- `engine/src/band/`: the backing band.
  - `BandChart`: chord symbols and charts, parsed on the control thread.
  - `BandVoicing`: guitar grips. `BandStyles`: the tables of styles and charts; patterns are strings,
    one character a step, and the tests check each fits its bar.
  - `Band`: the player, on the audio thread with fixed storage. It works each step out just before it
    is due and sends notes straight to the `HK_PART_BAND_*` parts.
  - `Dream`: slow music that plays itself on the same four parts (an exception to the Direction, permanent since 2026-11-09). A mood
    lists alternatives for its sounds, modes and surroundings; `dreamPlan` picks a piece's from its
    seed, and the engine and the player must use the same plan. While it plays its parts and the
    mood's ambience go through a room of their own (`dreamReverb_`, ringing on after it stops),
    while the keyboard keeps its patch's room; the engine tunes the dream's parts, and adds the
    binaural beat (`fx/Binaural.h`) after the rooms. A mood may leave out two steps of its modes
    from the phrases (`skip`, a five-note scale) or breathe (`breathSeconds`: the pads and drone
    swell with it, and the page says when to breathe in). Loop lengths must not line up within an hour,
    and a forecast note drawn solid must be played (`TestDream` checks both). The forecast lists the
    drums' strokes as `Stroke`, after everything else, never as phrase notes. The forecast reaches
    the app through a sequence count, never a lock. The band and a dream stop each other.
    `Dream::hear` takes the player's keys for the play-along switches; Only Right Notes is done
    in `Engine::dispatch`, which remembers the note each key sounds so its release matches.
    With no one playing, a piece must render exactly as before (keep `roll`'s random draws).
  - World moods (for Horizon, also in Hammerklavier's Dream): a mood's fields after `breathIn` default
    to the first fourteen moods' behaviour, and those must render byte for byte as before (null-test
    `hk_render --dream` against a build from before; draw no random numbers in a path the old moods
    take). `temperament` (a world tuning from `model/Temperament`, set on the dream's parts on home),
    `still` (drone music), `droneStep`, `down`, `dwell`, `grace`, and `rhythm` for a `Rhythm` voice.
    `dreamScales()` are the Western and jazz scales a player may choose in place of a mood's own.
  - An intro and a tag (`BandSettings::intro`, `ending`) move `bar_` in `endBar` past
    `followingBar`, so they stay out of a lesson and of marked bars (`Band::arranges`), whose plans
    count on `followingBar` alone. With both off the band plays exactly as before.
  - `BandLead`: a soloist on the keys part (`BandSettings::lead`, two hands or one line, and `seed`),
    for the world jazz app (plan: `docs/world-jazz-app.md`). The head is written once per chart and
    seed and must come back note for note on the last chorus and in the tag, in any key; solos are
    made a bar at a time. It draws only from its own random streams, and with the lead off the band
    must render byte for byte as before (null-test `hk_render --band` against a build from before).
    `TestLead` checks the head, the seeds, the chord tones on downbeats, the register and the rests.
  - `CompLesson`: learning to comp over the band. `Band` plans the lesson's hits two bars ahead
    (`followingBar` must go round as `endBar` does); with the piano unmuted its pianist plays exactly
    the planned hits, so what is shown is what plays (`TestComp` checks), and `Band::hearComp`
    judges the player's keys. With the lesson off the band renders exactly as before.
  - Those parts are past `kNumKeyboardParts`: keys, pedals, the looper, `resetLayout` and All Notes
    Off leave them alone, so a change of patch cannot stop the band. Building a part builds a piano
    model, so the app builds them off the main thread at the first Play, not at launch.
  - **Charts must stay legally clean**: generic forms, traditional tunes and works out of copyright
    worldwide only. Never add a chart from a song book or name a tune still in copyright. Those belong
    in a player's My Charts, which never ship.
- `engine/src/core/`
  - `Engine`: the event queue, key routing to the four parts (`hk_part`), the part mix and
    Morph, the room, the output stage and monitoring.
  - `Part`: one keyboard part. Owns its instruments, parameters and effects rack. Each
    instrument reads a private copy of the parameters, so an outgoing sound rings out with its
    old settings. Parts are built on the control thread and never freed on the audio thread.
  - `Parameters`: the single parameter table, which drives the API, presets and UI.
  - `Presets`: the factory library, with category, tags and instrument for each preset,
    stored as overrides of the defaults. Layered patches name a base preset and extra parts.
  - `Performer`: arpeggiator, strum and Chord Follow, one per part. `Looper`: records notes, not
    sound. Both run on the audio thread with fixed storage.
  - `Capture`: lock-free rings for takes. `MidiFile`: Standard MIDI Files and playback sequences.
    The player has a speed and a loop section; `fx/Metronome` clicks after the take is captured,
    so a click is never recorded.
  - `ModelBuilder`: worker thread that rebuilds models.
  - `RenderWorkers`: helper threads that render parts on other cores (see "Real time" below).
  - `ObjectExchange` / `LockFreeQueue`: real-time-safe hand-off.
  - `MidiParser`.
- `engine/src/model/KeyVoicing`: per-key voicing of an acoustic piano (16 quantities, an amount
  -1 ... 1 per key, 0 = as the knobs make it), kept in `ParameterStore` beside the parameters and
  built into the key models (`designKey`, `buildKeyModel`, the hammer's trims); never read on the
  audio thread. A neutral voicing must build every model bit for bit as before (`TestVoicing`).
  A new quantity is appended to `VoicingId` and the table, applied in the model, and gets a check in
  `TestVoicing`. `hk_render --voice ID=MIDI:AMOUNT[:REACH]` renders with it.
  The model's fitted constants are parameters too, in the groups Hammer, String, Bridge and Board
  Physics (`ParameterPage.calibrationGroups`): never on a sound page, only on the panel's Calibration
  page. Each default is the fitted value and goes through the same arithmetic as the constant it
  replaced (a multiplier of 1, or a corner frequency a float holds exactly), so a patch that leaves
  them alone renders bit for bit as before; keep it so when adding one.
- `engine/src/model/`: the physics. All of it runs off the audio thread except
  `HammerSimulator::simulate`, which runs at note-on.
  - `KeyDesign`: per-key scale design (lengths, tensions, B, hammer data).
  - `CalibrationData.h`: the tunable curves. `VoicingTable.h` is **generated**; don't hand-edit it.
  - `UnisonSolver`: Weinreich coupled strings.
  - `KeyModel`: modal coefficients.
  - `Hammer`: non-linear felt and travelling-wave interaction.
  - `Soundboard`: procedural impulse response.
- `engine/src/voice/`
  - `ModalKernel`: the SIMD hot loop.
  - `StringVoice`: one per key; a re-strike adds force to the ringing strings.
  - `SympatheticBank`.
- `engine/src/dsp/`: FFT, partitioned convolver, filters, delay line, SIMD helpers, denormal guard,
  `PitchBend` (the wheel: `BendGlide`, and `bendPoles` for a bank of modes). An instrument that
  can bend overrides `Instrument::setPitchBend`; one that cannot ignores it.
- `engine/src/fx/`: reverb (FDN), effects rack (phaser, chorus, echo), `AmbienceScene` (one
  generated scene), `Ambience` (two scenes and the surroundings), `CaseBody` (the wooden box, live
  modes driven by the bridge), mechanical noise (off by default), output stage.
- `app/Sources/DreamKit/`: what Hammerklavier and Horizon share, in `package` access: `EngineHandle`,
  `KeyboardPart`/`PartLayout`, `AudioHost`, the Dream player (`DreamModel`, `DreamNotes`,
  `DreamExport`), the theme (`Theme`, `Palette`, `Typography`, modifiers) and the controls
  (`Controls`, `SliderTrack`, `LedToggle`, `SelectBox`, `LED`). Hammerklavier re-exports it
  (`App/DreamKitImport.swift`), so its files need no import. A type moved here needs `package` on
  everything the apps use, and an explicit `package init` where they build it (memberwise
  initialisers stay internal). Nothing here may read Hammerklavier's settings or debug options:
  the app passes them in (`AudioHost.isMuted`, `DreamModel.exportFolder`).
- `app/Sources/Horizon/`: the world-music listening app (plan: `docs/world-dream-app.md`). A window
  (`ListenView`: sessions, `ScaleCircle` at true pitch, transport, the Flow switch: `FlowView`, light
  round a circle, or `TimelineFlowView`, the notes running through now, chosen from its menu) with the
  `ChooseView` (traditions, ragas by time of day) and `ScaleView` sheets, and a menu bar player,
  over `HorizonModel`, which owns the audio host, an engine and a `DreamModel`. `Session` lists the
  moods each session offers by name; `Catalog` holds the traditions, raga times and note names.
  `HorizonIcon` draws the Dock icon. `scripts/run_horizon.sh`; debug switches in `HorizonLaunchOptions`.
  `app/Tests/HorizonTests` drives each control through the calls its views make on a real engine and
  checks the rendered sound changes (two renders with the same choices must be identical): a new
  control gets a case there. `scripts/build_app.sh` builds either app (`PRODUCT=Horizon`).
- `app/Sources/Hammerklavier/`
  - `Engine/`: `EngineHandle` wraps every C call; `EngineController` is the main-actor hub.
    Every UI change to a sound goes through `setValue`, which records it in `EditHistory` (undo,
    per part, a gesture to a step); set values as a whole with `restore` so they are not recorded.
    `PracticeModel` holds the metronome, speed and loop.
  - `Audio/`: AVAudioEngine host; `TakeRecorder` writes takes off the audio thread.
  - `MIDI/`: CoreMIDI and UMP decoding. `KeyboardTouch` is the keyboard's velocity response (Light,
    Normal, Heavy or fitted to the player), applied in `MIDIEventRouter` to hardware notes only and
    kept in the app's defaults, never in a patch, with `MIDISettingsModel`. Program changes stop in
    the router and pick a set's song or a favourite (`selectProgram`); they never reach the engine.
    A second keyboard's channel is given to one part (`Engine::setChannelPart`, events marked
    `PerformanceEvent::keyboard`); the shared keys then leave that part alone. The panel is the
    MIDI indicator's popover.
  - `Views/`, `Theme/`, `Input/`. `Theme/Theme` holds the colour themes (dark and light) that
    `Palette` reads; a new theme rebuilds the window's views. Draw faint fills, borders and grid
    lines with `Palette.ink.opacity(…)` and shadows with `Palette.shadow(…)`, never `Color.white`
    or `.black`, so they work on a light theme too. Physical things (keys, knob caps, drawbars)
    keep fixed colours.
  - Every slider draws `Views/Components/SliderTrack` (the macro faders' thin track), with
    `TrackSlider` for a plain one; no system sliders.
  - Controls come from `Views/Components/Controls.swift` (`.buttonStyle(.capsule)`, `.textLink`,
    `LedToggle`, `SegmentedChoice`, `CloseButton`) and `.selectFrame()` for anything that opens a
    list: one 26 pt capsule (20 in toolbar rows), one amber border, sentence-case text in
    `Typography.control`. Amber means on; green (`Palette.led`) only means playing or MIDI arriving.
    No system-styled buttons, toggles or pickers on the app's own surfaces.
  - `Support/Backup`: everything the player made, to one `.hkbackup` and back (File menu). A new
    setting kept in the defaults that a player would miss goes in `Backup.defaultsKeys`. A restore
    is applied in `HammerklavierApp.init`, before the controller reads anything.
  - `Library/`: the library browser. `SoundPreview` plays a few notes when a sound is chosen, and
    `PresetScroller` steps through sounds from the header.
  - `Engine/SoundRandomizer`: the dice. Its tables list what may move and how far: add a new
    control there only if it shapes tone and cannot silence a patch.
  - `Band/BandModel` and `Views/Band/`: the Band page and chart library. The model polls before the
    window-visibility check, so practice carries on behind other windows.
  - `Demos/`: `DemoPlayer` plays the recordings in `Resources/Demos`. `make_synth_demo.py` and
    `make_demos.py` in `tools/analysis/` render them; re-render after changing the patches they use.
  - `Stage/`: macros and set lists. `MacroLibrary` holds each instrument's Default sliders, four per
    sound page; the player's connections and named sets are in `MacroSets.json`. A slider may only
    connect to a live knob on its own page, never one that rebuilds a model (`StageTests` checks the
    defaults). `Views/Stage/` is the stage view and the macro strip.
- `app/Sources/Voicing/`: a voicing curve's arithmetic (edits that blend over a reach, smoothing,
  handles), `PatchVoicing` (how a patch stores it) and value formatting, pure Swift, tested in
  `app/Tests/VoicingTests`. The panel is `Hammerklavier/Voicing/VoicingModel` and `Views/Voicing/`
  (⌥⌘V; `HK_VOICING=1`, `=demo`, `=calibration`). The engine holds the voicing; the app reads it when it
  saves (`PartPatch.voicing`, `UserPreset.voicing`) and sends it with every `restore`.
- `app/Sources/ChordTheory/`: chord naming with no dependencies, tested in `app/Tests/`.
- `app/Sources/Notation/`: a MIDI file's notes as a score (`Transcriber`: grid, staves, voices,
  note values, spelling, chords) and its layout in staff spaces (`ScoreLayout`), pure Swift and
  tested in `app/Tests/NotationTests`. The app reads files with `hk_midi_file_read_score`, keeps
  them in `ScoreModel`, and draws them in `Views/Score/ScoreStrip` with Bravura (SIL OFL, in
  `Resources/Fonts`). Its large-print size and high contrast are in `ScoreModel`; the strip draws
  at the size chosen or as large as its height fits, so everything drawn in points scales with it. A file needs a beat to be shown: a tempo, and a meter or notes on the grid.
- `app/Sources/Fretboard/`: where a guitarist plays what is held, pure Swift and tested in
  `app/Tests/FretboardTests`. `Tuning` (standard and bass match the engine's guitars), `Fingering`
  (a line by Viterbi over strings and hand positions; notes off the neck move by octaves, marked),
  `GripChooser` (a chord as a grip). `BandGrips` is a port of `BandVoicing`'s tables, so the
  fretboard and the band play the same shapes: change both together. The app draws it in
  `Views/Visualizer/FretboardView`, off by default, from the keys the poll already reads and the
  score's next notes; its settings are `@AppStorage` (`FretboardSettings`).
- `app/Sources/Accordion/`: the treble buttons of a button accordion, pure Swift and tested in
  `app/Tests/AccordionTests`. `AccordionLayout` gives each button's note for the C-system, the
  B-system (bayan), with 3 or 5 rows, and a diatonic G/C melodeon (push and pull), and the Mac key
  under it (`MacKeyboard`: ten keys a row by virtual key code, rows 1, Q, A, Z). The app draws it
  in `Views/Keyboard/AccordionView` in place of the piano keys when the player chooses it
  (`KeypadSettings`, `@AppStorage`), and `ComputerKeyboard` plays it through the same note calls as
  the piano keys: `-`/`=` octave, `[`/`]` velocity, and on a melodeon the space bar pulls the bellows.
- `app/Sources/AssistantKit/`: the assistant's connection to models through OpenRouter (Chat
  Completions, streamed), Foundation only, tested in `app/Tests/AssistantKitTests` without a
  network. Plan: `docs/ai-next-steps.md`. Requests are encoded with sorted keys (`APIJSON`) so a
  prompt cache sees the same bytes; a reply's `reasoning_details` go back unchanged; the history
  is only appended to; the key lives in the Keychain (`KeyStore`) and is never logged. The live
  round trip runs only with `OPENROUTER_LIVE=1 OPENROUTER_API_KEY=…` (it costs money).
- `app/Sources/Hammerklavier/Assistant/`: the assistant in the app. `AssistantSession` runs the
  conversation (stream a reply, run the tools it asks for, send the results, repeat; a snapshot of
  the whole setup before each message for Undo). `AssistantTools` defines the tools and carries them
  out through the controller's own calls (`EngineController+Assistant`); every argument is checked
  there. `AssistantPrompt` builds the system prompt from the app's tables (knobs, presets, styles,
  charts, moods), so new knobs and presets reach it unchanged; keep it free of anything that changes
  while the app runs, or the prompt cache misses. `AssistantAudition` renders a sound offline and
  measures it. The drawer is `Views/Assistant/` (⌘K). The key comes from `OPENROUTER_API_KEY`, else
  the Keychain. `HK_ASSISTANT=1` opens the drawer and `HK_ASSISTANT_PROMPT=path` writes the prompt.
  A new tool needs a definition, a case in `run`, a status line in `AssistantPanel.toolTitle`, and
  must go through the controller like the controls do.
  - Takes the assistant arranges: `AssistantTools+Takes` (write, read, edit, play, save), held in
    `ArrangementModel` and played, saved and exported by `EngineController+Arrangement` (a take is
    `.mid`, `.hkpatch` and `.hktake`). `AssistantAttachment` reads what the player attaches: pictures
    and PDF pages go to the model as images, text as text, and MusicXML and MIDI are read exactly
    and become the take. The model writes notes only to transcribe or compose; everything done by
    rule (key, swing, hands, simplify, comping) is an `edit_take` operation.
- `app/Sources/Arranger/`: music as tracks of notes in beats, pure Swift and tested in
  `app/Tests/ArrangerTests`. `NoteText` is the compact note text the model reads and writes
  (checked bar by bar); `ChordSymbol`/`ChordChart`; `Transforms` (transpose, key and mode, swing,
  stretch, quantize, hands, simplify, chord detection, comping); `MusicXMLReader`; `MidiWriter`,
  which marks each track's part with the text event `hk:part=NAME`. The engine's player sends a
  marked track's notes straight to that part, past its key range (`Engine::playToPart`); unmarked
  files play through the keys exactly as before.
- `tools/analysis/`: Python calibration tooling. `reference/` holds the manifest and licences
  only; the audio is gitignored.

## Rules that matter

- **Audio thread is sacred.** No allocation, locks, logging, or unbounded work inside
  `Engine::render` and everything it calls. Allocate in `prepare()` or constructors; build
  heavy objects on the `ModelBuilder` worker and publish them through `ObjectExchange`.
- **Adding a parameter**: append to `ParamId` *and* `kTable` in `core/Parameters.*`, in the
  same position.
  - Pick its `ParamScope`: `Live` is read per block or at note-on; `KeyModel` and
    `Soundboard` trigger a rebuild.
  - Set its instrument mask, its group (from `kGroups`), and its flags (`CHOICE` with
    `choices` labels, `TOGGLE`, `DRAWBAR`, `HIDDEN`).
  - Read it in the engine.
  - The UI picks it up automatically, and `TestParameters.cpp` then *requires* that it
    audibly changes the sound. If it only matters in some context, add that context in
    `contextFor`, and in `prerequisites` in `engine/tools/audit/main.cpp`.
  - Run `scripts/audit_controls.sh`. It sweeps each control on each instrument and part, through
    the same calls the app makes, and FAILs anything that has no effect or misses the engine.
  - Then `scripts/audit_audibility.sh --filter <id>`. It judges the control with a listener model
    (`engine/tools/audit/Perception`: level, spectrum, envelope, width, spectrogram, pitch, modulation)
    over nine points of its range, on a phrase and a held chord, and flags it if it is inaudible,
    barely audible, or has a dead stretch of travel. Flagged controls leave WAVs to check by ear.
- **Adding a preset**: add it to `Presets.cpp` inside its category block (categories are
  contiguous), then run `preset_levels.py` and adjust its `volume` override until it sits
  within ±3 dB. `library_check.py` then looks for silence, clipping, stuck tails and near-twins.
  `T(...)` is a layered patch with a category of its own; `L(...)` is one in Layers & Splits.
- **Changing the physics or defaults**: re-run `compare.py` against both reference sets, then
  `voice_keys.py` (loudness trims depend on everything upstream), then `key_scan.py` (no key
  may brighten as it decays or jump in brightness from its neighbours), then `hk_tests`.
  Record notable findings in `docs/CALIBRATION.md`.
- **String coupling** must stay in physical units: remove each key's `outputGain` before
  summing bridge forces and re-apply it at the receiving key. Mixing trimmed outputs makes the
  loop non-reciprocal and unstable; the coupling stability test guards this.
- **Hammer felt** is fitted per key and then smoothed across neighbours (`fitHammerSet`).
  Never feed per-key fits straight to the model: an unsmoothed runaway fit once produced
  metallic, plinky notes.
- Modal arrays are structure-of-arrays, padded to 4 floats (`padToSimd`) and 64-byte aligned
  (`AlignedBuffer`). Kernels assume that padding.
- Performance budget, on an Apple M2 Pro: `hk_bench` average ≤ 25 % of one core for one
  instrument, and `hk_bench 48000 - layered` (all four parts, two of them acoustic) ≤ 50 %. The
  worst 256-frame callback stays under 70 % of its deadline in both. Measured 2026-11-06:
  18 % and 45 %, worst about 30 % and 64 %. Check after touching voice, kernel, sympathetic,
  convolution or part-mixing code, on an idle machine: `hk_bench` is not a real audio thread, so
  other work pre-empts it. A high worst callback on a callback with no events, with a normal
  p99.9, is the machine and not the engine.
- **Real time.** A click or a late note is the worst thing this instrument can do.
  - `hk_bench` alone is not an audio thread. `realtime` makes it one (time-constraint priority in
    an audio workgroup, paced to the period); `scripts/stress_realtime.sh` is the check that counts.
    macOS runs a real-time thread only as fast as its deadline needs, so in `realtime` runs average
    load overstates what is used: judge those by missed deadlines. Judge capacity by doubling the
    sample rate, which halves every deadline.
  - Parts render on `RenderWorkers` when two or more sound. Each renders into its own buffer and
    the Engine sums them in a fixed order, so the output is bit-identical to one thread (tested).
    A part may therefore touch nothing another part touches. After changing shared state, build
    with `-fsanitize=thread` and run `hk_tests realtime`.
  - The app counts missed deadlines and device overloads, and shows them on the CPU meter. Near a
    deadline the load guard fades the quietest voices (`Instrument::shedVoices`).
- **One part sounds as it always did.** Main at unity with no other part enabled must pass through
  untouched: gains skip unity and an idle rack skips processing. To check a change that should be
  inaudible, null-test `hk_render` against a build from before it, with notes starting after
  0.2 s so smoothed parameters have settled (expect about -110 dB, floating-point rounding).
- **Sends, not output levels**, for anything with a tail (reverb, echo), so a patch change lets
  the tail ring out. Both are linear, so this does not change the steady-state sound.

## Conventions

- C++20, namespace `hk`; one module per header/source pair; Doxygen `/** */` on every type
  and non-trivial function, explaining the *physics or reasoning*, not just the signature.
- Units are SI throughout the model (m, kg, N, s, Hz). Decay rates are amplitude rates σ
  in 1/s (T60 = ln(1000)/σ).
- Swift: Swift 6 language mode, `@Observable` on the main actor, `///` doc comments, no
  force-unwraps on external data. All C API calls go through `EngineHandle`.
- Tests: add to `engine/tests/Test*.cpp` with `TEST_CASE` / `CHECK` / `CHECK_NEAR`.

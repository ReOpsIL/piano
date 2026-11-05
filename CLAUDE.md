# CLAUDE.md

Guidance for working in this repository. Hammerklavier is a physical-modelling keyboard
instrument made of a C++20 engine with a plain-C API and a SwiftUI macOS front end. The engine
hosts three instruments: an acoustic piano (grand, upright, fortepiano and harpsichord), an
electric piano (tine or reed), and a tonewheel organ with a rotary speaker. Presets
come from a factory library.

## Build, test, run

```sh
scripts/run.sh [--test] [--clean] [--no-launch] [--console]   # build C++ + app, then launch it
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j   # engine, tools, tests
./build/engine/hk_tests [filter]          # test suite (must stay green)
./build/engine/hk_bench                   # real-time performance (watch "worst callback")
./build/engine/hk_render --out x.wav --notes 60:0.7 --info   # offline render + physics diagnostics
swift build                               # app + engine via SwiftPM
swift run -c release Hammerklavier        # launch the app
scripts/build_app.sh                      # build/Hammerklavier.app bundle
python3 -P tools/analysis/compare.py ...  # calibration vs. reference recordings (docs/CALIBRATION.md)
python3 -P tools/analysis/voice_keys.py   # regenerate per-key loudness table
python3 -P tools/analysis/key_scan.py     # key-to-key consistency (metallic tails, outlier partials)
python3 -P tools/analysis/band_balance.py --max-midi 59  # 1/3-octave balance vs references (e.g. bass)
python3 -P tools/analysis/key_report.py pt.json --keys    # per-key deviations from a compare.py --json dump
python3 -P tools/analysis/note_compare.py A.wav B.wav --midi 36   # in-depth comparison of one note
python3 -P tools/analysis/fit_admittance.py [--apply]     # refit prompt decay (bridge admittance) to references
# Pianoteq reference (local install): make_note_midi.py -> Pianoteq --headless ... -> split_notes.py
# (see docs/CALIBRATION.md; reference/pianoteq_ny_d/ is local only)
python3 -P tools/analysis/preset_levels.py  # whole-library loudness check (+-3 dB around the median)
```

The engine is built twice, by CMake (`engine/CMakeLists.txt` globs `src/**/*.cpp`) and by
SwiftPM (`Package.swift`, target `PianoEngine`, `sources: ["src"]`). New source *directories*
under `engine/src` are picked up by both. New top-level engine folders must be added to both.

## Architecture (where things live)

- `engine/include/hk_engine.h`: the **only** host-facing API. Plain C, imported into Swift as
  `PianoEngine`. Keep it C-compatible and ABI-stable (append-only enums and structs).
- `engine/src/instruments/`
  - `Instrument.h`: the interface every instrument implements.
  - `piano/PianoInstrument`: strikes and plucks, dampers, pedals, two-way string coupling,
    sympathetic resonance, soundboard.
  - `electric/`: `EpVoice` (tine or reed modes, non-linear pickups), `EpAmp` (preamp and
    tremolo stages), `EpEffects` (phaser, chorus, tape echo), `ElectricPiano` (chain plus
    the shared `RotarySpeaker`).
  - `organ/`: `ToneGenerator` (91 wheels, gear-ratio tuning), `ScannerVibrato`,
    `RotarySpeaker`, `TonewheelOrgan` (contacts, click, percussion, leakage, preamp).
- `engine/src/core/`
  - `Engine`: hosts the instruments, the event queue, instrument switching with release
    tails, the room, the output stage and monitoring.
  - `Parameters`: the single parameter table, which drives the API, presets and UI.
  - `Presets`: the factory library, with category, tags and instrument for each preset,
    stored as overrides of the defaults.
  - `ModelBuilder`: worker thread that rebuilds models.
  - `ObjectExchange` / `LockFreeQueue`: real-time-safe hand-off.
  - `MidiParser`.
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
- `engine/src/dsp/`: FFT, partitioned convolver, filters, delay line, SIMD helpers, denormal guard.
- `engine/src/fx/`: reverb (FDN), mechanical noise, output stage.
- `app/Sources/Hammerklavier/`
  - `Engine/`: `EngineHandle` wraps every C call; `EngineController` is the main-actor hub.
  - `Audio/`: AVAudioEngine host.
  - `MIDI/`: CoreMIDI and UMP decoding.
  - `Views/`, `Theme/`, `Input/`.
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
    `contextFor`.
- **Adding a preset**: add it to `Presets.cpp` inside its category block (categories are
  contiguous), then run `preset_levels.py` and adjust its `volume` override until it sits
  within ±3 dB.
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
- Performance budget: `hk_bench` average ≲ 15 % of one core, worst 256-frame callback well
  below its deadline. Check after touching voice, kernel, sympathetic or convolution code.

## Conventions

- C++20, namespace `hk`; one module per header/source pair; Doxygen `/** */` on every type
  and non-trivial function, explaining the *physics or reasoning*, not just the signature.
- Units are SI throughout the model (m, kg, N, s, Hz). Decay rates are amplitude rates σ
  in 1/s (T60 = ln(1000)/σ).
- Swift: Swift 6 language mode, `@Observable` on the main actor, `///` doc comments, no
  force-unwraps on external data. All C API calls go through `EngineHandle`.
- Tests: add to `engine/tests/Test*.cpp` with `TEST_CASE` / `CHECK` / `CHECK_NEAR`.

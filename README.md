# Hammerklavier

A physical-modelling piano for macOS: a real-time C++ synthesis engine that
*computes* the sound of a concert grand from the physics of its hammers,
strings, bridge and soundboard (no samples), with a SwiftUI front end for
playing it and voicing it.

The approach is the same family as Pianoteq: modal synthesis of stiff,
coupled strings, excited by a non-linear hammer model and radiated through a
simulated soundboard.

## Features

- **Stiff-string modal synthesis**: every partial sits at its true
  inharmonic frequency, `f_n = n f0 sqrt(1 + B n^2)`, and has its own losses.
- **Coupled unisons (Weinreich model)**: the 2–3 strings of each note are
  coupled through the bridge and solved as a small complex-symmetric
  eigenproblem. This gives the piano's two-stage decay (fast prompt sound,
  long aftersound) and its natural beating.
- **Non-linear hammer**: Hunt–Crossley felt (`F = K c^p (1 + α ċ)`) against
  a travelling-wave string, oversampled at about 384 kHz. Louder playing
  shortens contact and brightens the tone, and the treble gets the multi-bump
  pulses of real pianos.
- **Procedural soundboard**: about a thousand plate-like modes rendered to a
  stereo impulse response, then applied with zero-latency partitioned FFT
  convolution.
- **Sympathetic resonance** of every undamped string, **dampers** with
  half-pedalling, **sostenuto** and **una corda** (the shifted hammer
  strikes fewer strings).
- **Action noises**: hammer and key-bed knock, damper felt, pedal thump.
- **FDN room reverb**, tilt EQ, stereo width and a safety limiter.
- **About 30 parameters** (hammer, strings, soundboard, action, tuning,
  room, output) and 8 factory presets.
- **Real-time safe**: the audio thread never allocates or locks. Model
  rebuilds run on a worker thread and are swapped in atomically.
- **Cheap to run**: about 10 % of one Apple M2 Pro core with 70 strings
  ringing under the sustain pedal.

## Repository layout

```
engine/                 Portable C++20 engine (no dependencies)
  include/hk_engine.h   Public C API (the only interface hosts use)
  src/api/              C API shim
  src/core/             Engine orchestration, parameters, presets, lock-free queues, model builder
  src/dsp/              FFT, partitioned convolution, filters, delay lines, SIMD helpers
  src/model/            Physics: scale design, hammer, coupled-unison solver, key models, soundboard
  src/voice/            Real-time modal kernel, per-key string voice, sympathetic bank
  src/fx/               Reverb, mechanical noise, output stage
  tests/                Unit + end-to-end tests (no framework needed)
  tools/render/         hk_render: offline renderer to WAV
  tools/bench/          hk_bench: real-time performance benchmark
app/                    SwiftUI macOS front end (SwiftPM target "Hammerklavier")
tools/analysis/         Python calibration tools (reference vs. engine comparison)
reference/              Manifest + licences of the reference recordings (audio not versioned)
docs/                   Design notes and calibration reports
```

## Building

Requirements: macOS 14+, Xcode 16+ (Swift 6 toolchain), CMake ≥ 3.21.
For the analysis tools: Python 3 with numpy and scipy.

### Engine, tools and tests (CMake)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/engine/hk_tests      # run the test suite
./build/engine/hk_bench      # real-time performance
```

### Desktop app (SwiftPM)

```sh
swift run -c release Hammerklavier     # build and launch
scripts/build_app.sh                   # assemble build/Hammerklavier.app
```

The app plays from any connected MIDI keyboard. You can also play it with
the mouse or the computer keyboard (`A W S E D …` for notes, `Z`/`X` to
change octave, `Space` for the sustain pedal).

## Offline rendering

```sh
# One note with physical diagnostics (string scaling, modes, decay times, hammer contact)
./build/engine/hk_render --out c4.wav --notes 60:0.7 --info

# A pedalled chord, a run, presets and parameter overrides
./build/engine/hk_render --out chord.wav --notes 48:0.6,55:0.6,64:0.7 --hold 4 --tail 3 --pedal
./build/engine/hk_render --out run.wav --seq "0:60:0.6:0.3,0.25:64:0.6:0.3,0.5:67:0.7:1.5"
./build/engine/hk_render --out felt.wav --notes 60:0.5 --preset Felt --param reverb_mix=0.1
```

## Calibration against real pianos

The default instrument is defined by smooth per-key curves in
`engine/src/model/CalibrationData.h`: inharmonicity, losses, bridge
admittance, hammer contact times and so on. Their starting values come from
the acoustics literature. They are then refined by comparing engine renders
with recordings of real concert grands, using identical analysis on both:

- f0 and the inharmonicity coefficient B
- stretch tuning
- per-partial decay rates (prompt sound and aftersound)
- attack spectral tilt
- spectral centroid

```sh
python3 -P tools/analysis/compare.py --source iowa_mis --dyn mf,ff
python3 -P tools/analysis/compare.py --source salamander_v3 --dyn v8,v16
```

The reference audio is not in the repository. It comes from:

- **University of Iowa Electronic Music Studios** — Steinway & Sons Model B
  (free to use without restriction).
- **Salamander Grand Piano V3** by Alexander Holm — Yamaha C5 (CC-BY 3.0).

See `reference/SOURCES.md` for download locations and attribution. Once the
files are in place, `reference/manifest.json` describes each one.

## Architecture in one picture

```
 MIDI / UI ──► lock-free event queue ──► key & pedal state ──► hammer simulation (force pulse)
                                                                     │
                                                                     ▼
                                         StringVoice per key: coupled-unison modal bank (SIMD)
                                                                     │ bridge force (panned)
                       sympathetic bank (open strings) ◄─────────────┤
                       action noises ────────────────────────────────┤
                                                                     ▼
                                       soundboard convolution (stereo IR, UPOLS)
                                                                     ▼
                                       body/direct mix ─► FDN reverb ─► tone / width / limiter
```

## License

MIT, see [LICENSE](LICENSE). Reference recordings are covered by their own
licences (see `reference/SOURCES.md`).

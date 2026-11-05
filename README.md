# Hammerklavier

A physical-modelling keyboard instrument for macOS. Its real-time C++ engine
*computes* every sound from the physics of the instrument, with no samples,
and a SwiftUI front end lets you play it, browse its library and voice it.

| Instrument | What is modelled |
|---|---|
| **Acoustic pianos**: concert, chamber and baby grands, uprights, honky-tonk, felt, fortepiano, harpsichord, electric grand | Felt hammers or quills, stiff coupled strings, longitudinal vibration, bridge, soundboard, dampers, pedals, sympathetic resonance, action noises |
| **Electric pianos**: tine and reed | Tine/tonebar or reed modes, a neoprene or felt hammer, non-linear magnetic or electrostatic pickups, an amplifier with drive, tone stack and stereo tremolo |
| **Tonewheel organ** | 91 gear-ratio-tuned tonewheels, nine drawbars with foldback, bouncing key contacts, single-trigger percussion, scanner vibrato and chorus, leakage, a tube preamp, a rotary speaker with inertia |

The library has **55 presets in 7 categories**, and the instruments expose about
70 parameters. The acoustic engine belongs to the same family as Pianoteq:
modal synthesis of stiff, coupled strings, excited by a non-linear hammer and
radiated through a simulated soundboard.

## The acoustic piano model

- **Stiff strings.** Every partial sits at its true inharmonic frequency,
  `f_n = n f0 sqrt(1 + B n^2)`, with its own internal and bridge losses.
  Stretch tuning follows the reference pianos.
- **Strings influence each other.** This happens in two ways:
  - *Within a note*: the 2–3 strings of each key are coupled through the
    moving bridge (Weinreich's model, solved exactly per partial). This gives
    the fast prompt sound, the long aftersound, and the slow beating.
    Uneven hammer contact and the weakly coupled horizontal polarization
    feed the aftersound.
  - *Between notes*: every undamped string resonates sympathetically with
    the bridge motion. That means all strings with the sustain pedal down,
    silently held keys, and the top 1.5 octaves, which have no dampers.
    This is one-way: sounding notes drive the open strings.
- **Non-linear string tension (Phantom).** Tension grows with the square of
  the string's motion. That produces phantom partials and rings the
  longitudinal string modes, around 1–2 kHz in the bass, which is the
  metallic clang of a piano bass. It grows quadratically with how hard you
  play.
- **Non-linear hammer.** Hunt–Crossley felt (`F = K c^p (1 + α ċ)`) strikes a
  travelling-wave string, oversampled at about 384 kHz. Louder playing gives
  shorter contact and a brighter tone. The felt is fitted per key and then
  smoothed across neighbouring keys, the way a technician evens out a set
  of hammers.
- **Plectrum mode** (harpsichord). The quill pushes the string and slips off
  in under 0.1 ms. An optional 4' octave choir is available.
- **Instrument size**, from a 1.1 m upright to a 3.1 m grand. Smaller sizes
  have shorter, stiffer bass strings and a smaller soundboard with sparser
  modes.
- **Procedural soundboard.** About a thousand plate-like modes plus a direct
  radiation path form a stereo impulse response, applied with zero-latency
  partitioned FFT convolution.
- **Dampers** support half-pedalling; there are also **sostenuto** and
  **una corda** (the hammer strikes fewer strings).
- **Action noises**: hammer and key-bed knock, damper felt, pedal thump.

## Shared output and performance

- **Room and output**: shared by all instruments. An FDN room reverb, tilt
  EQ, stereo width and a safety limiter.
- **Real-time safe**: the audio thread never allocates or locks. Model
  rebuilds run on a worker thread and are swapped in atomically. Switching
  instruments lets the previous one ring out.
- **Cheap to run**: about 15 % of one Apple M2 Pro core with 70 strings
  ringing under the sustain pedal (worst audio callback about 20 % of its
  deadline).

## Preset library

Click the preset name in the header, or press ⌘L, to open the library.

- **Browsing:** categories, favourites and recent presets in the sidebar;
  search by name, style or tag; filter by Acoustic, Electric or Organ.
- **Keyboard:** ↑/↓ auditions presets instantly while you browse, Return
  keeps the selection, Esc closes, ←/→ switches category, and ⌘[ / ⌘] step
  through presets.
- **User presets:** save your own sounds, then rename or delete them.
- **MIDI:** program change N selects factory preset N; the mod wheel
  switches the rotary speaker between slow and fast; CC11 acts as the swell
  (expression) pedal.

Categories: Grand Pianos (13), Uprights & Vintage (6), Felt & Creative (7),
Early Keyboards (4), Electric Pianos (10), Tonewheel Organs (13) and Studio
Tools (2). Every preset is level-matched to within ±3 dB of the library
median.

## Building

Requirements: macOS 14+, Xcode 16+ (Swift 6 toolchain), CMake ≥ 3.21. For
the analysis tools: Python 3 with numpy and scipy.

### Engine, tools and tests (CMake)

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/engine/hk_tests      # test suite, including the every-parameter-affects-the-sound sweep
./build/engine/hk_bench      # real-time performance
```

### Desktop app (SwiftPM)

```sh
swift run -c release Hammerklavier     # build and launch
scripts/build_app.sh                   # assemble build/Hammerklavier.app
```

The app plays from any connected MIDI keyboard; sources are connected
automatically, including hot-plugged ones. You can also play it:

- **Mouse**: click a key; the lower you click on the key, the louder the
  note. Drag across keys for a glissando.
- **Computer keyboard**: `A W S E D F T G Y H U J K O L P ;` play the notes,
  `Z`/`X` change octave, `C`/`V` change velocity, and `Space` holds the
  sustain pedal.

The parameter area shows only the controls of the active instrument:

- **Knobs**: drag (hold Shift for fine control), scroll, or double-click to
  reset.
- **Segmented controls** for choices.
- **Switches** for on/off parameters.
- **Drawbars** for the organ, with the registration shown (e.g. `888000000`).

For the organ, the pedal row becomes a rotary Slow/Fast switch. The header
also has a live spectrum analyser, level meters, and CPU and voice readouts.
User presets, favourites and the last session are stored in
`~/Library/Application Support/Hammerklavier/`.

## Offline rendering

```sh
# One note with physical diagnostics (string scaling, modes, decay times, hammer contact)
./build/engine/hk_render --out c4.wav --notes 60:0.7 --info

# Chords, runs, presets and parameter overrides
./build/engine/hk_render --out chord.wav --notes 48:0.6,55:0.6,64:0.7 --hold 4 --tail 3 --pedal
./build/engine/hk_render --out run.wav --seq "0:60:0.6:0.3,0.25:64:0.6:0.3,0.5:67:0.7:1.5"
./build/engine/hk_render --out organ.wav --preset "Jazz Percussion" --notes 48:0.8,55:0.8,60:0.8
./build/engine/hk_render --out ep.wav --preset "Tine Suitcase" --notes 52:0.7,59:0.7,64:0.7
```

## Sound quality: calibration and checks

The default acoustic piano is defined by smooth per-key curves in
`engine/src/model/CalibrationData.h`: inharmonicity, losses, bridge
admittance, hammer contact times, longitudinal speed and treble voicing. A
generated per-key loudness table sits in `VoicingTable.h`. The starting
values come from the acoustics literature. They are then fitted against
recordings of real concert grands, using the same analysis on both:

| Tool | What it checks |
|---|---|
| `compare.py` | Inharmonicity, stretch, per-partial decay (prompt sound and aftersound), attack tilt and centroid, note by note |
| `band_balance.py` | Third-octave spectral balance in the attack and sustain, e.g. for the bass register |
| `key_scan.py` | All 88 keys for metallic "boing" tails, outlier partials and brightness jumps between neighbouring keys |
| `voice_keys.py` | Per-key loudness voicing (regenerates `VoicingTable.h`) |
| `preset_levels.py` | Loudness of every preset in the library |

```sh
python3 -P tools/analysis/compare.py --source iowa_mis --dyn mf,ff
python3 -P tools/analysis/compare.py --source salamander_v3 --dyn v8,v16
python3 -P tools/analysis/band_balance.py --max-midi 59
python3 -P tools/analysis/key_scan.py
python3 -P tools/analysis/voice_keys.py
python3 -P tools/analysis/preset_levels.py
```

**Controls are verified to change the sound.** `engine/tests/TestParameters.cpp`
renders a musical phrase for every visible parameter at two settings and
fails if the change isn't audible. It also checks the physical direction of
the effect:

- brightness controls raise the spectral centroid;
- Sustain lengthens the decay;
- A4 shifts the pitch;
- the 4' drawbar adds the octave;
- percussion adds the third harmonic;
- the rotary rotors accelerate and brake.

Current agreement with the two reference pianos (median over 26 notes each):

| Metric | Difference |
|---|---|
| Stretch tuning | 2–2.5 cents |
| Attack spectral tilt | about 4 dB/oct |
| Inharmonicity | within ×1.4–1.5 |
| Prompt decay rate | within ×1.5–1.8 |

That is about the size of the differences between the two real instruments.

Recent fixes, all found by these tools after listening feedback, are listed
below. [docs/CALIBRATION.md](docs/CALIBRATION.md) has the details, the
physical reasoning and the known limitations.

- **Metallic, plinky single notes**: hammer-felt fits that ran away on some
  keys.
- **A "boing" under treble notes**: the hammer's push leaking into the
  soundboard.
- **Thin, twangy notes**: too much random variation in the bridge losses.
- **A bass that sounded like a bass guitar**: a treble voicing filter was
  accidentally cutting the bass above 2.7–6.5 kHz, the soundboard filtered
  out too much of the 40–100 Hz range, and the upper partials of bass
  strings died too fast. Phantom partials were added as well.

The reference audio is not in the repository. It comes from:

- **University of Iowa Electronic Music Studios** — Steinway & Sons Model B
  (free to use without restriction).
- **Salamander Grand Piano V3** by Alexander Holm — Yamaha C5 (CC-BY 3.0).

See `reference/SOURCES.md` for download locations and attribution. Once the
files are in place, `reference/manifest.json` describes each one.

## Architecture

```
 MIDI / UI ──► lock-free event queue ──► active instrument (previous one rings out on a switch)
                                             │
     ┌───────────────────────────────────────┼─────────────────────────────────────────┐
     │ Acoustic piano                        │ Electric piano          │ Tonewheel organ │
     │ hammer / quill pulse                  │ hammer pulse            │ key contacts    │
     │  ► StringVoice per key: coupled-unison│  ► tine/reed modes      │  ► 91 wheels    │
     │    modal bank (SIMD) + phantom partials│  ► non-linear pickup    │  ► perc / click │
     │  ► sympathetic bank, action noises    │  ► amp (drive, tone,    │  ► scanner vib. │
     │  ► soundboard convolution (stereo IR) │    tremolo / auto-pan)  │  ► preamp       │
     │                                       │                         │  ► rotary spkr  │
     └───────────────────────────────────────┴─────────────────────────┴─────────────────┘
                                             ▼
                          FDN room reverb ─► tone / width / volume / limiter ─► host
```

```
engine/                 Portable C++20 engine (no dependencies)
  include/hk_engine.h   Public C API (the only interface hosts use)
  src/api/              C API shim
  src/core/             Engine host, parameters, preset library, lock-free queues, model builder, MIDI
  src/instruments/      Instrument interface; piano/, electric/, organ/
  src/model/            Acoustic physics: scale design, hammer, coupled-unison solver, key models, soundboard
  src/voice/            SIMD modal kernel, per-key string voice, sympathetic bank
  src/dsp/              FFT, partitioned convolution, filters, delay lines, SIMD helpers
  src/fx/               Reverb, mechanical noise, output stage
  tests/                Unit, end-to-end and parameter-effect tests (no framework needed)
  tools/render/         hk_render: offline renderer to WAV
  tools/bench/          hk_bench: real-time performance benchmark
app/                    SwiftUI macOS front end (SwiftPM target "Hammerklavier")
tools/analysis/         Python calibration and sound-quality tools
reference/              Manifest + licences of the reference recordings (audio not versioned)
docs/                   Calibration method (CALIBRATION.md) and latest reports
CLAUDE.md               Contributor guide: build commands, architecture, real-time rules
```

## License

MIT, see [LICENSE](LICENSE). Reference recordings are covered by their own
licences (see `reference/SOURCES.md`).

# Hammerklavier

A physical-modelling keyboard instrument for macOS. Its real-time C++ engine
*computes* every sound from the physics of the instrument, with no samples,
and a SwiftUI front end lets you play it, browse its library and voice it.

| Instrument | What is modelled |
|---|---|
| **Acoustic pianos**: concert, chamber and baby grands, uprights, honky-tonk, felt, fortepiano, harpsichord, electric grand | Felt hammers or quills, stiff coupled strings, longitudinal vibration, bridge, soundboard, dampers, pedals, sympathetic resonance, action noises |
| **Electric pianos**: tine (Rhodes-style) and reed (Wurlitzer-style) | Tine/tonebar or reed modes, a neoprene or felt hammer, non-linear magnetic or electrostatic pickups, an amplifier with drive, tone stack and stereo tremolo, and the classic effects: phaser, chorus, tape echo, rotary speaker |
| **Organs**: tonewheel, transistor combo and pipe | 91 gear-ratio-tuned generators, nine drawbars with foldback, bouncing key contacts, single-trigger percussion, scanner vibrato and chorus, leakage, a tube preamp, a rotary speaker with inertia |
| **Synthesizer** | Two band-limited oscillators, sub and noise, up to five panned unison voices, a zero-delay resonant filter, two envelopes and an LFO |
| **Particles** | A granular instrument: each held note is a cloud of grains with their own pitch, pan and timing |

The library has **135 presets in 10 categories**, and the instruments expose about
132 parameters. Ambient scenes, recording and four layered parts sit on top of those. The acoustic engine belongs to the same family as Pianoteq:
modal synthesis of stiff, coupled strings, excited by a non-linear hammer and
radiated through a simulated soundboard.

## The acoustic piano model

- **Stiff strings.** Every partial sits at its true inharmonic frequency,
  `f_n = n f0 sqrt(1 + B n^2)`, with its own internal and bridge losses.
  Stretch tuning follows the reference pianos.
- **Strings influence each other.** This happens at three levels, all
  through the bridge:
  - *Within a note*: the 2–3 strings of each key are coupled through the
    moving bridge (Weinreich's model, solved exactly per partial). This gives
    the fast prompt sound, the long aftersound, and the slow beating.
    Uneven hammer contact and the weakly coupled horizontal polarization
    feed the aftersound.
  - *Between sounding notes, both ways*: every sounding string is driven by
    the bridge motion of all the others, so octaves, fifths and common
    partials exchange energy. The coupling works in physical units, so it
    is reciprocal, and it is stable even at maximum with dense pedalled
    clusters (this is tested).
  - *Open strings*: every undamped string resonates sympathetically. That
    means all strings with the sustain pedal down, silently held keys, and
    the top 1.5 octaves, which have no dampers.

  The *Sympathetic* control scales all string-to-string coupling.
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
- **Action noises**: the hammer and key-bed knock (the wooden "body" under
  every note, calibrated against the Model D), damper felt and pedal thump.
  Each has a level knob (Knock, Mechanics) and an on/off switch (Hammer
  Noise, Pedal Noise) in the Action card.

## Shared output and performance

- **Room and output**: shared by all instruments. An FDN room reverb, tilt
  EQ, stereo width and a safety limiter.
- **Real-time safe**: the audio thread never allocates or locks. Model
  rebuilds run on a worker thread and are swapped in atomically. Switching
  instruments lets the previous one ring out.
- **Cheap to run**: about 18–25 % of one Apple M2 Pro core with 70 strings
  ringing under the sustain pedal, full two-way coupling included. The
  worst audio callback is about 25–40 % of its deadline.

## Layers and splits

Four keyboard parts can play at once, each a complete sound with its own preset and controls.
They sit in the row of cards under the header.

| Part | Role |
|---|---|
| **Main** | The main sound. Always plays. |
| **Coupled** | A second sound stacked on Main. |
| **Lower** | A sound below the split point. Moving its Split moves Main and Coupled with it. |
| **Pedal** | A bass line: plays only the lowest note you hold, and ignores the pedals. |

- **Choosing a part:** click its card. The parameter cards and the library then work on that
  part. The light on the card switches it on or off.
- **Each part has:** level, pan, transpose, key range, velocity range, and options for pedals and
  low-note playing.
- **Shared settings:** Room, Output and Ambience apply to the whole patch.
- **Morph:** the strip beside the pedals balances Main and Coupled. Drag or scroll it, press `M` to
  glide from end to end, or `,` and `.` to nudge it. MIDI CC 16 drives it too.
- **Chord display:** the chord you play appears in large type over the visualiser.
- **Effects:** phaser, chorus and echo are available on every part, on the Effects & Room page.
- **Changing sounds:** the old sound and its echoes ring out while the new one takes over.
- **Saving:** a user preset saves the whole patch, with every part.

Each part you enable uses more CPU: four parts playing heavily take about 40% of one core on an
M2 Pro.

## Ambient sounds

Thirteen scenes are generated in real time rather than played from recordings: rain, wind, ocean,
room tone, vinyl, storm, stream, fire, forest, night, cave, city and cafe. They have their own
Ambience page, play with no keys held, sit in the same room as the instruments, and belong to the
whole patch.

- **Two scenes at once:** Scene 2 and Blend, for rain on the window with a fire in the room.
- **Motion and Tone:** how busy the scene is, and how dark or bright.
- **Surroundings:** Distance moves it away, Width spreads it, Evolve lets it wander slowly so it
  never sounds like a loop, and Duck lowers it while you play and brings it back in the pauses.

## Advanced controls

Cards with more to offer have an **advanced** switch in their corner. On the acoustic pianos this
reveals strings per note by register, polarisation, bridge reactance, board irregularity, felt
wear, soundboard onset and an aliquot string. Defaults are the calibrated values. The Keyboard &
Tuning page has seven historical temperaments, and Output has a three-band master EQ.

## Recording and playback

The transport sits at the end of the page tabs. Choose any of WAV (32-bit float), AAC and MIDI,
then press record. Takes are saved in `~/Music/Hammerklavier`, each with a `.hkpatch` file holding
the sound it was played on, because a MIDI file records only the performance.

The last take is ready to play at once, through whatever sound is selected, so one performance can
be tried on any preset. **Open Take…** in the `…` menu loads a saved take or any other MIDI file,
restoring its patch if it has one. Playback goes through the engine like live playing, so recording
while a take plays captures it on the new sound.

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
Early Keyboards (5), Electric Pianos (24), Tonewheel Organs (13), Combo & Pipe
Organs (6), Synthesizers (8), Particles (20), Layers & Splits (31) and Studio
Tools (2). Every preset is level-matched to within ±3 dB of the library
median.

The electric pianos include the classic tine-piano sounds of records:

- **Effects**: Phase, Funk Phaser, Chorus Ballad, Neo Soul, Rotary, Space
  Echo, Lo-Fi, Dreamy.
- **Amp and playing styles**: Suitcase and Fast Suitcase, Bell, Bark,
  Mellow, Jazz, Gospel Drive, Clean DI.
- **Reed pianos**: Classic, Growl, Tremolo, Phaser, Rotary.

Preset names are generic because the original instrument names are
trademarks.

## Building

Requirements: macOS 14+, Xcode 16+ (Swift 6 toolchain), CMake ≥ 3.21. For
the analysis tools: Python 3 with numpy and scipy.

### One command: build everything and launch

```sh
scripts/run.sh            # C++ engine + tools + tests (CMake), the app (SwiftPM), launch it
scripts/run.sh --test     # ... and run the engine test suite before launching
scripts/run.sh --clean    # rebuild from scratch
scripts/run.sh --console  # run attached to the terminal to see the app's log output
scripts/run.sh --no-launch  # build only (also: --debug for Debug C++ tools/tests)
```

If the app is already running, the script quits it first, so the freshly built
version is what opens.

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

## Checking the controls

```sh
scripts/audit_controls.sh
```

This proves every control works without anyone turning a knob, in about three minutes. It sweeps
each parameter on each instrument and on two parts, listens for a change in rendered audio, then
drives each control through the same calls the app makes and confirms the engine received it, on
the right part and no other. A control that does nothing fails it.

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
three references, using the same analysis on all of them:

- recordings of a real Steinway B (Iowa);
- recordings of a real Yamaha C5 (Salamander);
- **all 88 keys of Pianoteq 9's NY Steinway D**, rendered dry from a local
  Pianoteq installation.

| Tool | What it checks |
|---|---|
| `compare.py` | Inharmonicity, stretch, per-partial decay (prompt sound and aftersound), attack tilt and centroid, note by note |
| `band_balance.py` | Third-octave spectral balance in the attack and sustain, e.g. for the bass register |
| `key_scan.py` | All 88 keys for metallic "boing" tails, outlier partials and brightness jumps between neighbouring keys |
| `voice_keys.py` | Per-key loudness voicing (regenerates `VoicingTable.h`) |
| `preset_levels.py` | Loudness of every preset in the library |
| `key_report.py` | Per-key and per-octave deviations against a reference instrument, with flags |
| `note_compare.py` | In-depth comparison of one note: spectral balance, each partial's tuning, level, prompt and aftersound decay and beating, brightness over time, attack, body, stereo |
| `fit_admittance.py` | Refits the prompt-sound decay (bridge admittance curve) to all references |
| `make_note_midi.py`, `split_notes.py` | Render single test notes from any instrument (e.g. Pianoteq, headless) and register them as a reference |

```sh
python3 -P tools/analysis/compare.py --source iowa_mis --dyn mf,ff
python3 -P tools/analysis/compare.py --source salamander_v3 --dyn v8,v16
python3 -P tools/analysis/band_balance.py --max-midi 59
python3 -P tools/analysis/key_scan.py
python3 -P tools/analysis/voice_keys.py
python3 -P tools/analysis/preset_levels.py
python3 -P tools/analysis/compare.py --source pianoteq_ny_d --dyn mf --seconds 4.4 --json /tmp/pt.json
python3 -P tools/analysis/key_report.py /tmp/pt.json --keys
```

To create the Pianoteq reference yourself:

1. Save a dry preset (reverb and limiter off) through Pianoteq's
   `--serve` JSON-RPC interface.
2. Write a note sequence with `make_note_midi.py`.
3. Render it with `Pianoteq --headless --fxp ... --midi ... --wav ...`.
4. Cut it into single notes with `split_notes.py`.

See [docs/CALIBRATION.md](docs/CALIBRATION.md) for the exact commands.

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

Current agreement:

| Metric | vs. Pianoteq Model D (88 keys, per-octave medians) | vs. real Steinway B / Yamaha C5 (median over 26 notes each) |
|---|---|---|
| Inharmonicity | ×0.96–1.01 from A0 to G#7 | ×1.35–1.46 (shorter pianos with stiffer bass strings) |
| Stretch tuning | within 3 cents up to G#5, +6 to +8 in the top treble | 2 cents |
| Attack spectral tilt | within ±3.7 dB/oct | 3.3 dB/oct |
| Loudness across the keyboard | within 2.7 dB | — |
| Prompt decay rate (partial 1, early) | ×0.9–1.4 from A0 to G#5 | ×1.6–1.9 |

Recent fixes, all found by these tools after listening feedback, are listed
below. [docs/CALIBRATION.md](docs/CALIBRATION.md) has the details, the
physical reasoning and the known limitations.

- **Over-stiff bass strings**: up to 2.9× more inharmonic than the Model D,
  which gave a twangy, spring-like bass. The bass inharmonicity is now
  fitted key by key to the 9-ft Model D.
- **Missing wooden "body" under each note**: the energy below each note's
  fundamental was 14 dB under the Model D's. The hammer and key-bed knock
  is now calibrated against it.
- **Isolated metallic tones on some middle keys**: the longitudinal
  resonance was too narrow. It is now broader and fades out above C5.
- **Bass notes that sustained too evenly** (C2 decayed 2–4× too slowly after
  the attack, with too strong a fundamental and too sharp an onset): the
  bridge losses are now fitted to partials 1–6 of all references, not to the
  noisy fundamental alone, and the soundboard response builds up over 6 ms.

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
     │  ◄► two-way coupling via the bridge   │  ► preamp, phaser       │  ► scanner vib. │
     │  ► sympathetic bank, action noises    │  ► tremolo | rotary     │  ► preamp       │
     │  ► soundboard convolution (stereo IR) │  ► chorus, tape echo    │  ► rotary spkr  │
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

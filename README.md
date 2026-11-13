# Hammerklavier

A physical-modelling keyboard instrument for macOS. Its real-time C++ engine
*computes* every sound from the physics of the instrument, with no samples,
and a SwiftUI front end lets you play it, browse its library and voice it.
It is made for playing live: pick a patch and play. You can change a patch and
save it, but you should never have to.

![Hammerklavier playing a concert grand, with the keyboard, parts, knobs and chord display](docs/images/main.png)

| Instrument | What is modelled |
|---|---|
| **Acoustic pianos**: concert, chamber and baby grands, uprights, honky-tonk, felt, fortepiano, harpsichord, electric grand | Felt hammers or quills, stiff coupled strings, longitudinal vibration, bridge, soundboard, wooden case, dampers, pedals, sympathetic resonance, optional action noises |
| **Electric pianos**: tine (Rhodes-style) and reed (Wurlitzer-style) | Tine/tonebar or reed modes, a neoprene or felt hammer, non-linear magnetic or electrostatic pickups, an amplifier with drive, tone stack and stereo tremolo, and the classic effects: phaser, chorus, tape echo, rotary speaker |
| **Organs**: tonewheel, transistor combo and pipe | 91 gear-ratio-tuned generators, nine drawbars with foldback, bouncing key contacts, single-trigger percussion, scanner vibrato and chorus, leakage, a tube preamp, a rotary speaker with inertia |
| **Synthesizer** | Two band-limited oscillators with pulse width and sync, sub and noise, up to five panned unison voices, a drive stage, 2-pole, 4-pole, band, high and notch filters, Poly Mod, two envelopes, an LFO with five shapes and a delay, Mono and Legato with glide, Vintage and Pan Spread |
| **Particles** | A granular instrument: each held note is a cloud of grains with their own pitch, pan and timing. It can read its grains from what the other parts just played, and Freeze holds them. With no other part on, those patches play bell grains |
| **Guitars** | Six modelled strings in two polarisations, each sounding one note as on a real neck, with a resonant wooden body, the pluck's position and touch, and open strings in sympathy |
| **Drums** | A modelled kit and hand percussion on the General MIDI map: struck membranes with a falling pitch, snare wires, brushes, and cymbals of dozens of inharmonic modes that build up as they are played. Nothing is sampled |
| **Mallets and plucked strings** | Banks of decaying modes for vibes, marimba, xylophone, glockenspiel, celesta, kalimba, tubular bell, harp, clavinet, dulcimer and cimbalom |

The library has **565 presets in 20 categories**, and the instruments expose about
210 parameters. Ambient scenes, recording and four layered parts sit on top of those. The acoustic engine belongs to the same family as Pianoteq:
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
  have shorter, stiffer bass strings, a smaller soundboard with sparser modes
  and a smaller box. String length, board size and box size can also be set
  apart from each other (see [The Body page](#the-body-page)).
- **Procedural soundboard.** About a thousand plate-like modes plus a direct
  radiation path form a stereo impulse response, applied with zero-latency
  partitioned FFT convolution. Low modes reach both ears in step, which gives
  the sound weight; high modes are diffuse, which gives it width.
- **Wooden case.** Twenty low resonances of the rim, key-bed and air, ringing
  live with everything on the bridge. They carry the low frequencies that a
  soundboard cancels on its own.
- **Dampers** support half-pedalling; there are also **sostenuto** and
  **una corda** (the hammer strikes fewer strings).
- **Action noises** are off by default. *Hammer Noise* adds the audible knock
  and *Pedal Noise* adds the pedal thump, damper swish and dampers landing, in
  the Action card, with their levels on Knock and Mechanics. The case rings at
  each strike either way, because that is the instrument and not a noise.

## The Body page

![The Body page, with the Scale, Soundboard and Case cards](docs/images/body.png)

The **Body** page holds everything about the wooden instrument. It appears for the acoustic
pianos. Each control is a physical change, not an EQ, and every value is saved with a preset.

| Card | Control | What it does |
|---|---|---|
| Scale | **Piano Size** | Moves the strings, board and box together, from upright to concert grand |
| Scale | **String Length** | Bass and tenor speaking length. Longer strings are less stiff, so their overtones stay in tune. The top octaves do not change |
| Scale | **Board Size** | A larger board has more, lower modes and moves more air in the bass |
| Scale | **Box Size** | A larger case resonates lower |
| Soundboard | **Resonance** | How long the board rings |
| Soundboard | **Power** | How freely the board moves. More is louder and spends the strings faster: bigger but shorter notes |
| Soundboard | **Fullness** | How thick the sound is: more low-mid modes and more bass radiation, at about the same level |
| Soundboard | **Brightness**, **Body**, **Sympathetic** | Radiation balance, board versus bare strings, and string-to-string coupling |
| Case | **Resonance** | How strongly the rim and case vibrate with the strings |
| Case | **Ring** | How long the case rings on |
| Case | **Wood** | Soft wood absorbs and sounds dark. Hard maple is stiffer and holds its upper modes longer |
| Microphones | **Distance** | From close and bright to out in the hall |
| Microphones | **Angle** | Towards the bass side or the treble side |

## The guitar controls

The guitars have their own cards on the Sound page. Each value is saved with a patch.
The Guitar control chooses the instrument, all on the same engine: nylon, steel-string, archtop and
electric guitars, a double bass and an electric bass. Electric instruments have a magnetic pickup,
and for them Body is the speaker cabinet and Mic moves from the direct signal to the cabinet. Drive
pushes the amp past clean.

| Card | Control | What it does |
|---|---|---|
| Guitar | **Guitar** | Cedar or spruce classical |
| Guitar | **Hand** | Where the string is plucked: metallic by the bridge, sweet towards the neck |
| Guitar | **Touch** | From the soft flesh of the thumb, with almost no highs, to a sharp nail |
| Guitar | **Ring** | How long the strings ring |
| Guitar Strings | **Resonance** | Open strings ringing in sympathy |
| Guitar Strings | **Finger Noise** | The finger on the string |
| Guitar Strings | **Bass Tone** | How bright the three wound strings are when plucked |
| Guitar Strings | **Bass Ring** | How long their upper partials last. Too much sounds like a spring |
| Guitar Strings | **Stretch** | How sharp a hard pluck starts before the string settles |
| Guitar Strings | **Finger Stop** | How quickly a lifted finger stops the note |
| Guitar Body | **Body** | How much of the wooden box you hear |
| Guitar Body | **Mic** | From a hard bridge pickup to a microphone in the room |
| Guitar Body | **Knock** | The knock of the top at each pluck |
| Guitar Body | **Air** | The highs radiated by the top |

## Shared output and performance

- **Room and output**: shared by all instruments. An FDN reverb with Room, Plate, Chamber and
  Spring types and a send on every part, tilt EQ, a three-band master EQ, a compressor, tape
  saturation, stereo width and a safety limiter. Each part has its own three-band EQ.
- **Microphones**: Distance and Angle on the Body page, cheap enough for every piano part.
- **Real-time safe**: the audio thread never allocates or locks. Model
  rebuilds run on a worker thread and are swapped in atomically. Switching
  instruments lets the previous one ring out.
- **Cheap to run**: about 18–25 % of one Apple M2 Pro core with 70 strings
  ringing under the sustain pedal, full two-way coupling included. The
  worst audio callback is about 25–40 % of its deadline.
- **Quick to answer**: about 9 ms from the engine to the speakers on the default 128-frame
  buffer. Your MIDI keyboard adds its own delay.
- **Safe near the limit**: if a callback gets close to its deadline, the load guard fades the
  quietest voices instead of clicking. The CPU meter counts any click that does happen.

## Layers and splits

Four keyboard parts can play at once, each a complete sound with its own preset and controls.
They sit in the row of cards under the header.

![A layered patch: a tonewheel organ on Main with its drawbars, brass on Coupled, and Morph between them](docs/images/layers.png)

| Part | Role |
|---|---|
| **Main** | The main sound. Always plays. |
| **Coupled** | A second sound stacked on Main. |
| **Lower** | A sound below the split point. Moving its Split moves Main and Coupled with it. |
| **Pedal** | A bass line: plays only the lowest note you hold, and ignores the pedals. |

- **Choosing a part:** click its card. The parameter cards and the library then work on that
  part. The light on the card switches it on or off.
- **Each part has:** level, pan, transpose, key range, velocity range, Room Send, a three-band EQ,
  its own arpeggiator or strum, and options for pedals and low-note playing.
- **Shared settings:** Room, Output and Ambience apply to the whole patch.
- **Morph:** the strip beside the pedals balances Main and Coupled. Drag or scroll it, press `M` to
  glide from end to end, or `,` and `.` to nudge it. MIDI CC 16 drives it too.
- **Chord display:** the chord you play appears in large type over the visualiser.
- **Effects:** phaser, chorus and echo are available on every part, on the Effects & Room page.
- **Changing sounds:** the old sound and its echoes ring out while the new one takes over.
- **Saving:** a user preset saves the whole patch, with every part.

Each part you enable uses more CPU, and two or more parts share the work across cores: four parts
playing heavily take about 45% of one core's time in total, and under 25% on the busiest core, on an
M2 Pro.

## Playing live

- **Stage view** (⇧⌘S): the patch, the next patch and the chord in large type, with little to mis-click.
- **Set lists:** songs in order, each with its patches. Arrow keys step them. Without a set, they
  step your favourites. A set can also step from a learned MIDI note or controller, or from two
  quick taps of the sustain pedal if you turn that on.
- **Choosing a sound:** scroll over the sound's name in the header, or over a part's card, to step
  through the library. Scrolling over any list of choices, such as an ambient scene or an
  oscillator's waveform, steps through its options.
  Each sound plays a few notes when you choose it, here and in the library, so you hear it without
  touching a key. Your own playing cuts the phrase off. Turn **play notes** off in the library's
  footer for a gig. Set lists, ⌘[ and ⌘] always change sound silently.
- **Dice:** the button beside the sound's name moves many of its controls at random, from the
  saved patch, so it stays that patch however often you roll. Volume, tuning, tempo and playing
  tools stay put. The arrow next to it steps back, and Save Current As… keeps a sound you like.
- **Macros:** four faders on every patch, each moving several controls at once. The centre is the
  patch as saved, and a double-click returns to it.
- **CPU meter:** in the header, with the count of any clicks. Click it for the details and the
  audio buffer.
- **All Notes Off:** ⌘.

## The backing band

The **Band** page gives you a band to play over: guitar, bass, drums and piano. Choose a style, press
Play, and play. Choosing a style also sets the tempo, the sounds and the chords it is usually heard
with, so one choice is enough. The guitar button beside the tempo starts and ends the band from
anywhere, including the stage view.

- **Styles**: 38, in Jazz, Blues, Latin, Funk & Soul, Rock & Pop, Country & Folk and Spanish. Some are
  played by fewer players, as they would be: bluegrass has no drums, and a fingerpicked guitar is its
  own bass.
- **Chords**: 76 charts in any key, in a library you can search by name or by chord, with a large
  section for jazz harmony practice. **Edit chords** takes your own, typed as a player writes them:
  `Dm7 G7 | Cmaj7 | Cmaj7`. Bars split at `|`, the chords of a bar share it evenly, and a dot holds a
  chord, so `C . . G7` is three beats and one.
- **My Charts** keeps your own charts on this Mac. Type one in and save it, or use **Import Charts**
  with a text file: each title on a line, its chords below, and a blank line between charts.
- **Players**: each has a sound, a level and a light. Turn a light off to take that part yourself.
- **Band vs Keys** balances the band against what you play, without touching your patches. Up favours
  the band: your keyboard parts give way, by up to 30 dB, while it plays. Down turns the band down.
- **Busy**, **Feel** and **Swing** set how much they play, how exact they are, and how late the
  off-beats fall.
- **Left hand sets the chords**: while the band plays, the chord you hold below middle C replaces the
  chart from the next beat, and those keys do not sound. The band stays on that chord when you let go.

For practice:

- **Click two bars** of the chart to go round them. Click again to clear.
- **Count-In** gives up to four bars of sticks. **Choruses** ends the band by itself after that many
  times round.
- **Climb** adds to the tempo each time round, and **Keys** moves up a semitone or a fourth, so a form
  gets played in all twelve. Both return to where you started when the band stops.

It is a player and not a sequencer: there are no tracks to fill in, and each pass comes out a little
different. The guitar plays real grips, chosen by where the hand already is, the piano plays rootless
voicings that move as little as they can, the bass works out a new walking line from the chords each
time, and the drummer plays a fill into the top of the chart. Press Play again to finish on a last
chord at the next bar, and once more to stop at once. The band has parts of its own, so changing the
sound you play on leaves it alone, and it keeps its own tempo.

**Chord on keys** lights the chord the band is on across the keyboard, in blue so it never reads as a
sounding key: the root strongest, with a white dot, and the other chord notes softer. **Scale** puts a
small dot on the notes of a scale that fits the chord. Each has its own switch, so either can show alone. The menu beside them sets where they show: one octave from
middle C (the default), two octaves, or every octave.

A take records the band with you. The audio is exactly what you hear. The MIDI file keeps your keys on
channel 1 and the band in a track of its own: guitar on 2, bass on 3, piano on 4 and drums on 10, so
another program can give each its own sound. Playing a take back here plays your keys only.

The charts are generic forms, traditional tunes and music long out of copyright. Nothing comes from
any song book. Tunes still in copyright are yours to add to My Charts, for your own use.

## Demos

The **Demos** button beside the transport plays seven pieces, each made only from this instrument's
own patches: Nebula (synths and particles), Neon Drive (synthwave), Cathedral (pipe organ, choir and
bells), Paris Night (an accordion waltz), Blue Hour (a jazz band), Rain Room (felt piano and rain)
and Bach's Prelude in C. They are recordings, so they do not change the sound you have selected.
`tools/analysis/make_synth_demo.py` and `make_demos.py` render them again from the engine.

## A one-player band

Everything here is saved in the patch, so choosing a sound brings it with it.

- **Tempo:** one clock for the whole patch. Tap it with `\`.
- **Arpeggiator and strum:** on any part, on that shared clock.
- **Chord Follow:** a held chord plays its root on another part, such as Pedal. It runs on the audio
  thread, so it cannot lag, and it can feed the arpeggiator to turn a left hand into a walking bass.
- **Looper:** records notes rather than sound, per part, so a loop follows any patch change. Tab
  arms, closes and overdubs. Shift-Tab stops.
- **Freeze:** the backquote key holds what Particles last heard.

## Ambient sounds

Thirty scenes are generated in real time rather than played from recordings. They have their own
Ambience page, play with no keys held, sit in the same room as the instruments, and belong to the
whole patch.

| Kind | Scenes |
|---|---|
| Water | Rain, Roof Rain, Storm, Ocean, Beach, Stream, Waterfall, Harbour, Underwater |
| Air and weather | Wind, Snowstorm, Far Thunder |
| Living things | Forest, Jungle, Night, Pond |
| Indoors | Room, Fire, Cafe, Audience, Clock |
| Places and travel | Cave, City, Train, Cabin, Temple |
| Machines and space | Vinyl, Radio, Space |
| Tuned | Chimes (Temple is tuned too) |

- **Two scenes at once:** Scene 2 and Blend, for rain on the window with a fire in the room.
- **Motion and Tone:** how busy the scene is, and how dark or bright.
- **Detail:** the steady bed against the single sounds in it, such as drops, birds and bells.
- **Key:** tunes Chimes and Temple to your song.
- **Surroundings:** Distance moves it away, Width spreads it, Drift moves it from side to side, and
  Evolve lets it wander slowly so it never sounds like a loop.
- **Low Cut:** takes out the rumble, to keep a scene off your left hand.
- **Swell and Swell Time:** the scene rises and falls like breathing.
- **Duck and Follow:** Duck lowers it while you play and brings it back in the pauses. Follow does
  the opposite: it grows while you play and fades when you stop.

## Advanced controls

Cards with more to offer have an **advanced** switch in their corner. On the acoustic pianos this
reveals strings per note by register, polarisation, bridge reactance, board irregularity, felt
wear, soundboard onset and an aliquot string. Defaults are the calibrated values. The Keyboard &
Tuning page has seven historical temperaments, and Output has a three-band master EQ.

## Recording and playback

The transport sits at the end of the page tabs. Choose any of WAV (32-bit float), AAC and MIDI,
then press record. Takes are saved in `~/Music/Hammerklavier`, each with a `.hkpatch` file holding
the sound it was played on, because a MIDI file records only the performance. The audio is the
engine's final output, so it holds everything you hear: every part, the band, the room and the
master volume.

The last take is ready to play at once, through whatever sound is selected, so one performance can
be tried on any preset. **Open Take…** in the `…` menu loads a saved take or any other MIDI file,
restoring its patch if it has one. Playback goes through the engine like live playing, so recording
while a take plays captures it on the new sound.

## Preset library

Click the preset name in the header, or press ⌘L, to open the library.

![The preset library with categories, search and tags](docs/images/library.png)

- **Browsing:** categories, favourites and recent presets in the sidebar;
  search by name, style or tag; filter by instrument.
- **Keyboard:** ↑/↓ auditions presets instantly while you browse, Return
  keeps the selection, Esc closes, ←/→ switches category, and ⌘[ / ⌘] step
  through presets.
- **User presets:** save your own sounds, then rename or delete them.
- **MIDI:** program change N selects factory preset N; the mod wheel
  switches the rotary speaker between slow and fast; CC11 acts as the swell
  (expression) pedal.

Categories: Grand Pianos (34), Uprights & Vintage (16), Felt & Creative (18), Early Keyboards (10),
Electric Pianos (49), Tonewheel Organs (38), Combo & Pipe Organs (18), Synthesizers (8), Poly Synths
(47), Bass & Leads (39), Arps & Motion (24), Mallets & Plucked (38), Guitars (21), Basses (8), Drums (8), Accordions (37), Particles (36),
Layers & Splits (81), Style Sets (33) and Studio Tools (2). Every preset is level-matched to within
±3 dB of the library median.

Accordions has folk sounds (musette, Irish, Cajun, klezmer, tango bandoneon) and jazz sounds
(cassotto, bebop, oboe and bassoon registers), with Stradella and oom-pah left hands and two-handed
splits. Style Sets are complete layered setups for ballad, gospel, 80s pop, film and jazz.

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
scripts/stress_realtime.sh   # worst playing on a true audio thread, and at twice the load
swift test                   # Swift tests: chord naming, set lists, macros, MIDI stepping
```

### Desktop app (SwiftPM)

```sh
swift run -c release Hammerklavier     # build and launch
scripts/build_app.sh                   # assemble build/Hammerklavier.app
scripts/package_release.sh 1.0.0       # disk image for download (--pkg, --universal, --push USER/GAME)
scripts/package_horizon.sh 0.1.0       # the same for Horizon, the world-music listening app
scripts/release_hammerklavier.sh 1.0.0 # build the disk image and publish it as a GitHub release
scripts/release_horizon.sh 0.1.0       # the same for Horizon (needs gh: brew install gh && gh auth login)
```

The app plays from any connected MIDI keyboard; sources are connected
automatically, including hot-plugged ones. You can also play it:

- **Mouse**: click a key; the lower you click on the key, the louder the
  note. Drag across keys for a glissando.
- **Computer keyboard**: `A W S E D F T G Y H U J K O L P ;` play the notes,
  `Z`/`X` change octave, `C`/`V` change velocity, and `Space` holds the
  sustain pedal. On stage, ←/→ step patches and ↑/↓ step songs, `Esc` leaves
  the stage view, `Tab` works the looper, `\` taps the tempo, and the backquote
  key freezes Particles.

The parameter area shows only the controls of the active instrument:

- **Knobs**: drag (hold Shift for fine control), scroll, or double-click to
  reset.
- **Segmented controls** for choices.
- **Switches** for on/off parameters.
- **Drawbars** for the organ, with the registration shown (e.g. `888000000`).

For the organ, the pedal row becomes a rotary Slow/Fast switch. The header
also has a live spectrum analyser, level meters, a voice count and a CPU meter. The meter shows the
average load, the slowest recent callback and any clicks. Click it for details and the buffer setting.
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

A locally licensed sampled grand, played through `tools/aurender`, is a further reference for the
Midnight Grand and Midnight Felt patches. The default piano is not fitted to it.

| Tool | What it checks |
|---|---|
| `compare.py` | Inharmonicity, stretch, per-partial decay (prompt sound and aftersound), attack tilt and centroid, note by note |
| `band_balance.py` | Third-octave spectral balance in the attack and sustain, e.g. for the bass register |
| `key_scan.py` | All 88 keys for metallic "boing" tails, outlier partials and brightness jumps between neighbouring keys |
| `voice_keys.py` | Per-key loudness voicing (regenerates `VoicingTable.h`) |
| `preset_levels.py` | Loudness of every preset in the library |
| `library_check.py` | Silence, clipping, offset, stuck tails, slow speaking and near-identical patches, across the library |
| `key_report.py` | Per-key and per-octave deviations against a reference instrument, with flags |
| `note_compare.py` | In-depth comparison of one note: spectral balance, each partial's tuning, level, prompt and aftersound decay and beating, brightness over time, attack, body, stereo |
| `fit_admittance.py` | Refits the prompt-sound decay (bridge admittance curve) to all references |
| `tools/aurender` | Plays test notes through an installed Audio Unit instrument and records them |
| `make_note_midi.py`, `split_notes.py` | Render single test notes from any instrument (e.g. Pianoteq, headless) and register them as a reference |

```sh
python3 -P tools/analysis/compare.py --source iowa_mis --dyn mf,ff
python3 -P tools/analysis/compare.py --source salamander_v3 --dyn v8,v16
python3 -P tools/analysis/band_balance.py --max-midi 59
python3 -P tools/analysis/key_scan.py
python3 -P tools/analysis/voice_keys.py
python3 -P tools/analysis/preset_levels.py
python3 -P tools/analysis/library_check.py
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
| Attack spectral tilt | within ±3.4 dB/oct up to G#5, −5 to −6 above | 3.3 dB/oct |
| Loudness across the keyboard | within 3.0 dB | — |
| Prompt decay rate (partial 1, early) | ×0.9–1.4 from A0 to G#5 | ×1.6–1.9 |

Recent fixes, all found by these tools after listening feedback, are listed
below. [docs/CALIBRATION.md](docs/CALIBRATION.md) has the details, the
physical reasoning and the known limitations.

- **Bass notes that faded too fast in the middle of their tone**: the 500–1500 Hz band of A1–C3
  lost up to 6.6 dB more than the Model D in the first 1.5 s. It now sits within about 3 dB.
- **A low end that sounded like a ship's horn**: the left and right channels
  were out of phase at 100–400 Hz (−0.4 to −0.8, against +0.5 to +0.8 on the
  references) and cancelled each other. Soundboard stereo now depends on
  frequency: low modes stay in step, and high modes spread apart.
- **A case that only heard the hammer**: the wooden box rang at each strike but
  never with the strings. It now follows the bridge, which brought 125–250 Hz
  in the attack to within 2 dB of the Model D (it was up to 7 dB short).
- **A boom under the top notes**: a full case strike on keys whose notes die
  in a fraction of a second. The strike now fades above C6.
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

The engine is portable C++20 with no dependencies, and hosts see only one plain-C header. The
SwiftUI app is one such host; the command-line tools are others.

```mermaid
flowchart TB
    subgraph app["SwiftUI app (app/Sources/Hammerklavier)"]
        direction LR
        views["Views<br/>cards, library, parts, keyboard, visualiser"]
        controller["EngineController<br/>main-actor hub"]
        handle["EngineHandle<br/>wraps every C call"]
        io["AudioHost, MIDI, TakeRecorder"]
        views --> controller --> handle
        io --> handle
    end

    api["hk_engine.h<br/>the only host-facing API, plain C"]
    tools["hk_render, hk_bench,<br/>hk_param_audit, hk_tests"]
    handle --> api
    tools --> api

    subgraph engine["C++20 engine (engine/src)"]
        direction TB
        core["core/<br/>Engine, Part, Parameters, Presets, Performer,<br/>Looper, RenderWorkers, ModelBuilder, Capture"]
        instruments["instruments/<br/>piano, electric, organ, synth,<br/>particles, modal"]
        model["model/<br/>KeyDesign, Hammer, UnisonSolver,<br/>KeyModel, Soundboard"]
        voice["voice/<br/>ModalKernel, StringVoice, SympatheticBank"]
        fx["fx/<br/>reverb, effects rack, ambience,<br/>case, noises, output stage"]
        dsp["dsp/<br/>FFT, convolver, filters, SIMD"]
        core --> instruments
        core --> fx
        core --> model
        instruments --> voice
        instruments --> fx
        voice --> dsp
        fx --> dsp
        model --> dsp
    end
    api --> core
```

### How a block of audio is made

Audio runs in blocks of 64 samples. Events are read at the start of a block. Each part then renders
on its own, across up to three cores when two or more parts sound, and they share one room and one
output stage. Parts are summed in a fixed order, so the sound is bit-identical to one thread.

```mermaid
flowchart LR
    input["MIDI, on-screen keys,<br/>take playback"] --> queue["Lock-free<br/>event queue"]
    queue --> perform["Performer, Looper<br/>Chord Follow, arp, strum"]
    perform --> route["Key routing<br/>split, velocity, transpose"]

    route --> main & coupled & lower & pedal

    subgraph parts["Four parts, each with its own instrument, parameters and effects"]
        main["Main"]
        coupled["Coupled"]
        lower["Lower"]
        pedal["Pedal"]
    end

    main & coupled --> morph["Morph"]
    morph --> mix(("Part mix<br/>level, pan"))
    lower & pedal --> mix

    mix --> ambience["Ambience<br/>two generated scenes"]
    ambience --> room["FDN room<br/>reverb send"]
    room --> output["Output stage<br/>EQ, tone, compressor, tape,<br/>width, volume, limiter"]
    output --> host["Audio out"]
    output -.-> capture["Capture rings<br/>to TakeRecorder"]
```

### Inside the acoustic piano

A strike becomes a force pulse from the non-linear hammer. That pulse rings the modal strings of one
key, and everything else follows from the force those strings put on the bridge.

```mermaid
flowchart TB
    key["Key down"] --> hammer["HammerSimulator<br/>felt on a travelling-wave string,<br/>about 384 kHz"]
    hammer -- "force pulse" --> voice["StringVoice, one per key<br/>coupled-unison modal bank (SIMD)<br/>up to 480 modes"]
    voice --> phantom["Phantom partials<br/>longitudinal modes"]
    phantom --> bridge(("Bridge"))
    bridge -- "two-way coupling<br/>between sounding keys" --> voice
    bridge --> sympathetic["SympatheticBank<br/>open strings"]
    sympathetic --> bridge
    noises["MechanicalNoise<br/>off by default"] -.-> bridge

    bridge --> board["Soundboard<br/>stereo convolution"]
    bridge --> box["CaseBody<br/>20 live modes,<br/>30 to 330 Hz"]
    hammer -- "strike" --> box
    bridge --> strings["Bare strings"]

    board -- "Body, Power" --> sum(("Stereo<br/>out"))
    box -- "Case Resonance" --> sum
    strings -- "1 - Body" --> sum
```

### Who runs what

The audio thread never allocates, locks or logs. Anything slow happens elsewhere and arrives by an
atomic hand-off at a block boundary, so a knob can trigger a full rebuild while you play.

```mermaid
sequenceDiagram
    participant UI as Main thread (UI, MIDI)
    participant W as ModelBuilder worker
    participant A as Audio thread

    UI->>A: Notes and pedals, through the lock-free queue
    UI->>A: Live parameters, through relaxed atomics
    UI->>W: Rebuild parameter changed (scope generation bumped)
    W->>W: Design 88 keys, fit and smooth hammers,<br/>solve unisons, build modal banks
    W->>W: Synthesise the soundboard response and FFT kernels
    W-->>A: Publish through ObjectExchange
    A->>A: Swap in at the next block, while strings ring on
    A-->>W: Retire the old objects, which the worker frees
    A-->>UI: Meters, scope and take audio, through atomics and rings
```

### From parameters to a playable model

All the physics is built off the audio thread, from smooth per-key curves and a generated loudness
table. Only the hammer simulation runs at note-on.

```mermaid
flowchart LR
    params["Parameters<br/>size, length, stiffness, tuning"] --> design
    curves["CalibrationData.h<br/>fitted per-key curves"] --> design["KeyDesign<br/>length, tension, wire,<br/>hammer of each key"]
    design --> fit["fitHammerSet<br/>fit felt, smooth across keys"]
    design --> unison["UnisonSolver<br/>Weinreich coupled strings"]
    fit --> keymodel["KeyModel<br/>modal coefficients"]
    unison --> keymodel
    trims["VoicingTable.h<br/>generated loudness trims"] --> keymodel
    keymodel --> set["ModelSet<br/>published to the audio thread"]

    refs["Reference notes<br/>Steinway B, Yamaha C5,<br/>Model D"] --> tools["tools/analysis<br/>compare, band_balance,<br/>key_scan, voice_keys"]
    set -. "offline renders" .-> tools
    tools -. "refit" .-> curves
    tools -. "regenerate" .-> trims
```

### Source layout

```
engine/                 Portable C++20 engine (no dependencies)
  include/hk_engine.h   Public C API (the only interface hosts use)
  src/api/              C API shim
  src/core/             Engine, parts, parameters, preset library, performer, looper, render workers,
                        capture, MIDI files, model builder
  src/instruments/      Instrument interface; piano/, electric/, organ/, synth/, particles/, modal/
  src/model/            Acoustic physics: scale design, hammer, coupled-unison solver, key models, soundboard
  src/voice/            SIMD modal kernel, per-key string voice, sympathetic bank
  src/dsp/              FFT, partitioned convolution, filters, delay lines, SIMD helpers
  src/fx/               Reverb, effects rack, ambience, wooden case, mechanical noise, output stage
  tests/                Unit, end-to-end and parameter-effect tests (no framework needed)
  tools/render/         hk_render: offline renderer to WAV
  tools/bench/          hk_bench: real-time performance benchmark
  tools/audit/          hk_param_audit: proves every control changes the sound
app/                    SwiftUI macOS front end and chord naming (SwiftPM)
scripts/                Build, launch, control-audit and real-time stress scripts
tools/analysis/         Python calibration and sound-quality tools
reference/              Manifest + licences of the reference recordings (audio not versioned)
docs/                   Roadmap, calibration method and latest reports, README images
CLAUDE.md               Contributor guide: build commands, architecture, real-time rules
```

## License

MIT, see [LICENSE](LICENSE). Reference recordings are covered by their own
licences (see `reference/SOURCES.md`).

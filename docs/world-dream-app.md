# World Dream: plan for a second app

Drafted 2026-11-12. Working name **Horizon** (a placeholder until a real name is chosen).

A listening app that plays slow, endless music from the world's traditions (ragas, maqamat,
gamelan, Japanese and Celtic modes, Western and jazz scales) for working and coding, yoga,
relaxation, meditation and sleep. It is built on Hammerklavier's engine and its Dream player, in
this repository, as a second app beside Hammerklavier.

The UI mock is a design canvas: https://claude.ai/artifact/BwL3JQ2Audr8fiKWttdQVQ (private to its
owner until shared; "The screens" below says what it shows).

## Direction

Like Hammerklavier's, these rules decide what belongs.

1. **Choose and press Play.** A session, a tradition and a scale, or just a session: the app picks
   the rest. Nothing to set up, no keyboard needed.
2. **It is a player, not a sequencer.** No tracks, no notes to edit. The same choices and seed play
   the same piece, as Dream does now.
3. **It stays out of the way.** It lives in the menu bar as well as its window, starts in one click,
   and never surprises: no sudden loud events, especially in Focus.
4. **The traditions are treated with care.** Scales, their rules and their tunings come from the
   traditions' own theory and are checked by people who play them. Where a piece simplifies (a
   raga without its full grammar), the app says so.
5. **Hammerklavier stays as it is.** Everything shared goes through the engine, and Hammerklavier's
   Dream must render exactly as before unless a player picks something new.

## Who it is for, and the sessions

A session is the first choice. It sets the shape of the music; the tradition sets its colour.

| Session | What it does | Built on |
| --- | --- | --- |
| **Focus** (work, coding) | Steady and low in surprise: fewer glints, no key wandering, soft dynamics. Timer in blocks of 25, 50 or 90 minutes with a gentle bell at the end. | Dream's density and sections, with the energy moves narrowed |
| **Yoga** | A slow pulse optional (a frame drum or tabla cycle), a bell to start and close. Pace set by the class length. | Dream, plus rhythm cycles (phase 5) |
| **Relax** | Dream as it is now, in a tradition's scale. | Dream |
| **Meditate** | Drone first: a tanpura or shruti box, few phrases, interval bells (every 5 or 10 minutes) and breath pacing. | Dream's drone, `breathSeconds` |
| **Sleep** | Fades out on a timer; binaural beat optional; darker sounds. | Dream's timer and `fx/Binaural` |

## The traditions

The first release covers what the engine can play well now, and grows with new instruments.

| Tradition | Scales to start with | Tuning | Instruments now / later |
| --- | --- | --- | --- |
| **Hindustani** (North India) | The 10 thaats, and ragas by time of day: Bhairav (dawn), Todi, Bilawal, Marwa and Purvi (sunset), Yaman (evening), Bageshree, Darbari and Malkauns (night) | Just intonation from the drone, per raga | Modal bells, plucked strings, pads / tanpura, sitar, bansuri, tabla |
| **Carnatic** (South India) | A dozen common melakartas (Shankarabharanam, Kharaharapriya, Kalyani, Mayamalavagowla, Todi…) | Just intonation | Same, plus veena later |
| **Arabic maqam** | Rast, Bayati, Hijaz, Saba, Sikah, Nahawand, Kurd, Ajam | Quarter tones (24-TET) | Plucked strings, pads / oud, qanun, ney, riq, darbuka |
| **Turkish makam** (later) | Rast, Uşşak, Hicaz, Segah | 53 commas to the octave | Later: ney, kanun, oud |
| **Gamelan** (Java, Bali) | Slendro (five near-equal steps), pelog (seven unequal) | Their own tunings, not 12-note | Modal metallophones and gongs: a strong fit now |
| **Japanese** | In, yo, hirajoshi, iwato | Equal or just | Koto (plucked), shakuhachi later |
| **Celtic** | Dorian, Mixolydian, Aeolian over a drone | Just | Harp, nylon guitar, pipes drone (synth) |
| **Western** | Major, the three minors, the 7 church modes, pentatonics, blues | Equal, or a historical temperament | Everything Hammerklavier has |
| **Jazz** | Modes of melodic and harmonic minor, bebop, diminished, whole tone | Equal | Everything Hammerklavier has |

Names of ragas, maqamat and scales are traditional and free to use. As with the band's charts,
nothing that is a copyrighted composition is ever shipped.

## What already exists

From the engine (`PianoEngine`), used unchanged:

- **Dream** (`engine/src/band/Dream`): drifting tape loops of different lengths, a pad that holds a
  chord for half a minute, a drone, glints, sections that move the energy, a forecast of what comes
  next, deterministic pieces from a seed, a timer and fade, breathing, play-along switches.
- **14 moods** with three alternative sounds per voice, and the factory library behind them.
- **Instruments**: modal (bells, mallets, kalimba, plucked strings), guitar (nylon, steel, bass),
  synth, Particles (granular), electric piano, organ, piano, drums.
- **Tuning**: per-note cents (`model/Temperament`, seven temperaments), the dream's own A4 (440,
  432, 174).
- **Surroundings**: 30 generated scenes (Temple, Stream, Forest, Jungle, Rain, Chimes, Cave…), the
  dream's own room, binaural beats.
- **Offline render** (`hk_render --dream`, the app's Save to File), and the real-time machinery.

From the app (Swift):

- `EngineHandle`, the audio host, `DreamModel`, `DreamTimeline`, `DreamExport`, the theme and
  controls, Backup, and the assistant (`AssistantKit` and the session around it).

## What is new

### In the engine (shared, so Hammerklavier's Dream can use it too)

1. **Scales with more than 12-note thinking.**
   - A mode becomes a list of degrees, each a cents value above home (not a semitone), with its
     own count: 5 (pentatonic, slendro), 6 (blues, whole tone), 7, or 8 (bebop, diminished).
   - Optional: different degrees going up and coming down (a raga's aroha and avaroha; Saba's
     octave that is not an octave), the notes to dwell on (vadi, samvadi; a maqam's ghammaz), and
     notes only passed through.
   - The phrase maker reads those rules: a degree only used descending is never stepped to going up.
   - Today's moods become the same data with 7 degrees in 100-cent steps, and must render exactly
     as before (`TestDream` gains a null test).
2. **Drone moods without chord changes.** A mood can leave out the pad's chords and hold Sa and Pa
   (home and fifth) or home and fourth, as a tanpura does. Key wandering off (a raga never moves).
3. **Tuning that follows the scale.** Each note the dream plays is tuned to its degree's cents.
   - For the instruments that tune at note-on (synth, modal, Particles, guitar) this is a frequency
     per note, cheap and live.
   - The piano and the electric piano tune when their model is built; a world mood using them builds
     its tuning once at Play, and turns off key wandering.
4. **Glides.** Phrases may slide into a note (meend), shake around it (gamak) or reach it from a
   quarter tone away, as the tradition does. Bends today are per part (`Instrument::setPitchBend`),
   which suits a single melodic line; overlapping notes need per-note bends later.
5. **Rhythm cycles** (phase 5). Talas (teental 16, rupak 7, jhaptal 10), Arabic iqa'at (maqsum,
   baladi, samai 10/8) and a gamelan gong cycle, played quietly by a hand drum or a gong, optional
   in every session. Patterns are strings of steps, as the band's are, and tests check each fits
   its cycle.
6. **A listening-only engine set-up.** Hammerklavier's engine builds four keyboard parts; this app
   needs none, and builds its dream parts at the first Play. To check: memory and start-up time with
   only the dream's four parts.

### New instruments, in order of effort

| Instrument | Built from | Effort |
| --- | --- | --- |
| Gamelan metallophones, gongs | Modal models | Small: new models and presets |
| Santur, qanun, koto | Modal plucked/struck strings, or the piano's string model | Small to medium |
| Harmonium / shruti box | Organ reed or synth | Medium |
| Oud | A new guitar type: fretless, short scale, paired courses, round back | Medium |
| Frame drums, riq, darbuka | Drum kit membranes | Medium |
| Tabla | Loaded membrane with harmonic modes, modal | Medium to large |
| Tanpura, sitar | Strings on a curved bridge (jawari): the buzz is new physics | Large: research |
| Bansuri, ney, shakuhachi | No wind model yet; a breathy synth for a start | Large for a real model |

Each new sound follows Hammerklavier's rules: presets within ±3 dB (`preset_levels.py`), checked by
`library_check.py`, and calibrated against licensed reference recordings where they exist.

### In the app

- A second SwiftPM executable target, `Horizon`, in this repository.
- A shared Swift library, `DreamKit`, moved out of `app/Sources/Hammerklavier`: `EngineHandle`, the
  audio host, `DreamModel`, `DreamNotes`, `DreamExport`, the theme, palette and controls. Both
  apps depend on it. Hammerklavier keeps working exactly as now after the move. (`DreamTimeline`
  stays in Hammerklavier: it draws on the keyboard's layout.)
- The new screens (below), a menu bar player, and its own settings and backup.

## The screens

The mock shows four screens and the menu bar player, in Hammerklavier's Graphite colours with a
warmer accent per tradition.

1. **Listen** (the main window). The piece now: tradition, scale and its time of day, a large
   circular view of the drone and the notes as they sound, the session, timer and Play. Below, the
   four voices (drone, melody, texture, rhythm) as plain level sliders, and the surroundings.
2. **Choose.** Sessions across the top (Focus, Yoga, Relax, Meditate, Sleep); traditions as cards;
   each tradition's scales as a list with a short description and, for ragas, the time of day.
   "Now" suggests a raga that suits the hour.
3. **Scale.** The scale on a circle: each degree at its true pitch, with how far it is from the
   piano's note in cents, going up and coming down, and the notes it dwells on. Play any degree to
   hear it over the drone.
4. **Menu bar player.** Play, the piece, the session and its time left, and the next piece: enough
   to run all day without the window.

Play-along with a MIDI keyboard is a drawer, not a screen: the keyboard plays in the scale's tuning
(Only Right Notes), and the dream makes room.

## Phases

1. **Share the code.** Move the shared Swift into `DreamKit`; Hammerklavier builds and its tests
   pass unchanged. A bare `Horizon` target that plays a Hammerklavier mood.
   - [x] Done 2026-11-12: `DreamKit` holds the engine wrapper, audio host, Dream player, theme and
     controls. Horizon has the Listen window (sessions, the scale circle, transport, coming-up
     notes, the session's other moods, key, length, density, tuning, binaural) and the menu bar
     player, playing the existing Dream moods chosen per session. Since then: the Choose and Scale
     screens, the Flow view and a Dock icon. Not yet: an app bundle, and the listening-only
     engine set-up.
2. **Scales and tuning in the engine.** Cents degrees, 5 to 8 notes, up and down rules, drone moods,
   per-note tuning, glides. Null test for every existing mood. Hammerklavier's Dream gains a Scale
   choice as the first use.
   - [x] Done 2026-11-12, differently in two places:
     - Tunings are six new temperaments (Rast, Bayati, Sikah, Raga, Slendro, Pelog), twelve offsets
       on home, which every tunable instrument already applies; the dream sets them on its parts.
       One tuning per pitch class carries a scale, including Rast's B half-flat and the B flat it
       falls to. Hammerklavier's Tuning page offers them too. The organ stays in equal (gears).
     - A mood keeps seven steps; five- and six-note scales leave steps out of the phrases, so
       eight-note scales (bebop, diminished) are not offered. Twenty scales replace a mood's own
       (`dreamScales`, Hammerklavier's Scale select, Horizon's Scale screen).
     - Drone moods (`still`): home and its drone note (Pa, or Ma for a raga without a fifth),
       no chord changes, no wandering. Descending forms (`down`), notes to dwell on (`dwell`).
     - Glides are grace notes (a quick touch of the note above), not bends: a bend moves a whole
       part, so a slow slide would warp every ringing note. Real slides wait for per-note bends.
     - The fourteen first moods, the piano and the band render byte for byte as before (null test
       with `hk_render` against the build before, 2026-11-12).
3. **First release of Horizon.** Sessions, the traditions the existing instruments play well
   (Western, jazz, Japanese, gamelan, Celtic, Hindustani and Arabic with modal and plucked sounds and
   pads), the menu bar player, export. Checked with players of each tradition.
   - [x] Built 2026-11-12: 22 moods (six Hindustani ragas and two with tabla cycles, three
     Carnatic, six maqamat, slendro, pelog, hirajoshi, miyako-bushi, Highland), each within about
     2.5 dB of Sleep. Choose by tradition, ragas by time of day; the Scale screen; the Flow view.
     Not yet checked by players of each tradition.
4. **Instruments.** Gamelan and santur first, then oud and frame drums, then harmonium and tabla,
   then the tanpura and sitar research.
   - [x] A first set from existing models, 2026-11-12 (category World): Tanpura Drone and Shruti
     Box (synth drones in their place), Bamboo Flute, Oud (the guitar model by the bridge), Koto,
     Gamelan Saron, Gamelan Bonang, Gong Ageng, Singing Bowl, Hand Drums, Tabla Tones, Frame Drums.
     Not yet: new physics (a fretless oud, the tabla's loaded head, the jawari bridge).
5. **Rhythm cycles** for Yoga and as an option everywhere.
   - [x] A Rhythm role, 2026-11-12: a cycle of strokes as a string (keherwa, teental, maqsum), on
     hand drums, soft strokes dropping out when the music is sparse. Not yet: an option for every
     mood, or the gamelan's gong cycle as drums.
6. **Later.** Turkish makam (53 commas), Persian dastgah, the assistant ("forty-five minutes for an
   evening yoga class"), an iPhone and iPad version (the engine is portable; the piano model's load
   is the question there).

## Checks

- `hk_tests` stays green; `TestDream` gains scale rules (a descending-only degree is never reached
  going up), tunings (each degree within a cent of its table), and the null test of existing moods.
- `hk_bench` and `scripts/stress_realtime.sh` with a world mood and glides.
- `hk_render --dream` renders an hour of each new mood: no clicks, no stuck notes, levels within
  ±3 dB of the others.

## Open questions

- The name.
- Who checks each tradition: a Hindustani and a Carnatic musician, an Arabic musician, a gamelan
  player.
- Reference recordings for the new instruments, and their licences.
- Price and where it is sold (itch.io, as Hammerklavier, or the Mac App Store, which needs the
  sandbox).
- Whether Hammerklavier's Dream gets the world moods too, or only the scale choice.

# World Jazz: plan for a third app

Drafted 2026-11-13. Working name **Combo** (a placeholder until a real name is chosen).

A listening app for working, above all for coding: a small group that plays jazz, Latin, African,
Caribbean, world fusion and indie music for hours, never the same twice and never in the way. It is
built on Hammerklavier's engine, its band and the shared `DreamKit`, in this repository, beside
Hammerklavier and Horizon.

Horizon plays slow music that drifts (sleep, meditation, calm focus). Combo plays music with a
pulse, tunes, solos and grooves, at the level of a good café: alive enough to lift the mood, calm
enough to think through.

## Direction

These rules decide what belongs. The first three are the reason the app exists.

1. **Pleasant for hours.** Nothing in it may make a listener reach for the volume or the skip
   button: no sudden loud events, no shrill or harsh sounds, no level jumps between tunes, no
   silence between them, no hectic passages while someone is concentrating. If in doubt, softer.
2. **Never boring.** Very generative, with variance at every scale, from the touch of a note to the
   course of an afternoon. An hour of a station should not repeat a tune, a groove in the same key
   and tempo, or a solo's phrase.
3. **Very versatile.** Many genres, many groups, many tempos and moods, all from the instruments the
   engine has, and growing as it gains new ones.
4. **Choose and press Play.** A station, or nothing at all: the app picks the rest. It is a player,
   not a sequencer: no tracks, no notes to edit. The same station and seed play the same set.
5. **For listening, not playing.** No keyboard, no MIDI input, no play-along.
6. **Steered, not edited.** The listener can say more of this, less of this, calmer, livelier or
   skip, and the station leans that way. That is the whole of the control surface while it plays.
7. **The traditions are treated with care.** Grooves, scales and forms come from the traditions'
   own practice and are checked by people who play them.
8. **Legally clean.** Every tune is generated. Forms are generic, as the band's charts are, and no
   melody or chart of a composition still in copyright is ever shipped or imitated.
9. **Hammerklavier and Horizon stay as they are.** Everything shared goes through the engine; with
   the new features off, the band and Dream render exactly as before.

## Listening while working: what "pleasant" means in practice

These are design constraints, checked by tests and measurements, not wishes.

- **Level.** Every tune, every station and every section sits within ±1.5 dB of the station's
  loudness (short-term loudness, measured on renders). Solos never stand more than a few dB over the
  comping. A gentle output stage holds peaks; no pumping.
- **Brightness.** A ceiling on high-frequency energy per station: cymbals and hi-hats are mixed low
  and dark, crashes are rare and soft, leads stay out of the shrill register (no lead line above
  about C6 except short touches). Measured as spectral centroid and 3–8 kHz share on renders.
- **No surprises.** No hits louder than the groove around them; drum fills capped in level and
  length; endings ring out instead of stopping dead; tempo never jumps within a tune.
- **Continuity.** Tunes follow each other without a gap: a segue on a shared chord, a short
  rubato bridge, or the drummer carrying the pulse into the next groove. A change of key moves by a
  near relation (a fourth, a fifth, a relative key) unless the station is resting.
- **Intensity.** One **Energy** setting, from Background (sparse comping, few solos, no drum
  fills, moderate tempos) to Lively. Background is the default. Within a set, intensity rises and
  falls in long waves, as Dream's sections do, never to more than the setting allows.
- **Ear fatigue.** No figure repeats identically for more than a few bars; no ostinato in the
  same register for more than a couple of minutes; long tones and space between phrases.
- **Focus timer.** Optional blocks of 25, 50 or 90 minutes; at the end the set winds down to a
  soft tag instead of a bell.

## Variance: where it comes from

The generator varies at six scales. Each has its own random stream from the set's seed, so a change
at one scale never shifts another (as Dream keeps its random draws apart).

| Scale | What varies |
| --- | --- |
| **The station**, over hours | A slow walk between neighbouring styles: a bossa set drifts to samba, then to a jazz waltz, then back. Weights from the station, bent by the listener's more and less. |
| **The set**, over half an hour | An arc of energy and tempo; a key centre that wanders by near relations; a rotation of groups (trio, then quartet, then a duo). |
| **The tune**, a few minutes | A generated form (12-bar, 16, 32 AABA, a modal vamp, an open groove), tempo inside the style's range, meter (4, 3, 6/8, sometimes 5 or 7 where the style has them), key, the group, a generated head. |
| **The chorus** | Who solos and in what order, trading fours or not, reharmonisation (tritone substitutes, passing diminished chords, borrowed chords, pedal points), the comping style for this chorus, a stop-time or a break now and then. |
| **The bar** | Which comping, bass and drum pattern of the style plays, fills, the soloist's phrase and rest, call and response between the soloist and the comping. |
| **The note** | Velocity, timing feel per style (laid-back swing, on top in Latin, ahead in highlife), ghost notes, voicing inversions, string and register choice. |

Variance must not mean randomness. A solo is built from a motif that comes back changed; a set has
an arc; a style keeps its idiom. And the generator remembers what it played in the last hour
(forms, keys, tempos, grooves, motifs) and avoids repeating it, with fixed storage on the audio
thread.

## What already exists

From the engine (`PianoEngine`), used unchanged or extended:

- **The band** (`engine/src/band/Band`): 37 styles in jazz, blues, Latin, funk and soul, rock and
  pop, country and folk; walking and patterned bass; drums with hand percussion (congas, bongos,
  clave, cowbell, shaker); a pianist who comps; Busy, Feel, swing; intro and tag; drum fills. Four
  parts (`HK_PART_BAND_GUITAR`, `_BASS`, `_DRUMS`, `_KEYS`) that the keyboard never reaches.
- **Charts** (`BandChart`) and **guitar grips** (`BandVoicing`).
- **Dream**: a phrase maker, sections that move the energy, deterministic pieces from a seed, world
  scales and tunings (`model/Temperament`, `dreamScales`), rhythm cycles, the forecast.
- **Instruments**: piano (grand, upright), electric piano, organ with rotary, synth, Particles,
  modal (vibes, marimba, balafon, kalimba, gamelan, steel-like bells), guitars and basses (archtop,
  nylon, steel, electric, upright, fretless-like), drums. About 450 factory presets, already within
  ±3 dB of each other.
- **Offline render** (`hk_render`), the real-time machinery and its checks.

From the app (Swift): `DreamKit` (engine wrapper, audio host, theme, controls), `ChordTheory`,
`Arranger` (transforms, comping, reharmonisation), the assistant.

## What is new

### In the engine (shared, so Hammerklavier's Band can use it too)

1. **A lead voice.** Today the band only accompanies. A `Lead` role in `Band`:
   - **Heads**: an original melody over the generated form, built from a motif and its variations,
     aiming at the chord's guide tones as the harmony moves, with the phrase lengths of the style.
   - **Solos** with a shape: motif, development, rests, call and response with the comping, a build
     over choruses that stays inside the Energy setting. Note choice from chord and scale (bebop
     passing notes in swing, the mode in a vamp, a pentatonic over highlife, a maqam over a drone).
   - Each lead instrument has its own idiom: vibes and piano lines, guitar lines by fret position
     (as `Fretboard` does), organ with held notes and the rotary, a balafon's repeated notes.
   - First on the Keys part (no change to the C API): piano trio, guitar trio, vibes quartet. Then a
     new `HK_PART_BAND_LEAD`, appended, for a soloist beside the comping piano.
2. **An arranger.** Intro, head, solos passed round, trading fours, head out, a tag that rings out,
   and a segue into the next tune. The comping thins under a soloist; the bass may take a chorus
   with the drums on brushes. Builds on the band's intro and tag.
3. **A tune generator.** Forms, chord progressions and reharmonisations from the station's style and
   seed, with the legal rule above: generic progressions only, nothing modelled on a song.
4. **A set player.** Tunes in sequence, the station's walk between styles, the energy arc, gapless
   segues, the memory of what was played. Deterministic from the seed.
5. **New styles**, as table entries and pattern strings (the tests check each fits its bar):
   - Latin: son montuno, songo, guajira, baião, partido alto, cumbia, afro-Peruvian landó.
   - African: highlife, soukous and Congolese rumba (interlocking guitars), Afrobeat at a low
     energy, Ethio-jazz in its own modes (tizita, bati, ambassel, anchihoye), mbira and balafon
     patterns.
   - Caribbean: calypso, soca at a low energy, a steel-pan group.
   - World fusion: jazz over a drone, maqam and raga colours over a groove (Horizon's tunings).
   - Indie: lo-fi, neo-soul, dream pop, chamber-folk, slow math-rock textures, on electric piano,
     synth, Particles and clean guitars.
   - Jazz: more of it (ECM-like open trio, organ trio, cool, hard bop at a gentle tempo).
6. **More parts**, if the soloist and percussion need them: appended to `hk_part`, checked with
   `hk_bench 48000 - layered band` and `scripts/stress_realtime.sh`.
7. **Loudness and brightness** measured per tune at render time, so the station can keep the level
   steady across groups and genres.

### New instruments, in order of effort

| Instrument | Built from | Effort |
| --- | --- | --- |
| Steel pan | Modal models | Small |
| Kora, ngoni | Modal plucked strings, or the guitar model with harp-like strings | Small to medium |
| Talking drum, djembe, shekere | Drum kit membranes and shakers | Medium |
| Mbira with its buzz | Modal with a rattle | Medium |
| Horns: sax, trumpet, trombone, flute | A wind model (reed or lips on a bore). Shared with Horizon's bansuri and ney | Large: research |

Until the wind model exists, the groups lead with what already sounds real: vibes, piano, guitar,
organ, electric piano, marimba and balafon. Synth brass is not used as a soloist.

### In the app

- A third SwiftPM executable target, `Combo`, on `DreamKit`, with its own settings and backup.
- **Stations**: named starting points that set weights over styles, groups, tempos and energy
  ("Late-night trio", "Havana morning", "Lagos to Lisbon", "Rainy-day indie"). Their names never
  borrow an artist's or a record's.
- **Now playing**: the style, the group, the form as it goes by, who is soloing, the chords.
- **Steering**: more of this, less of this, calmer, livelier, skip. Each moves the station's
  weights a little and is kept, so a station becomes the listener's own over time.
- **Menu bar player**: play, skip, energy, the station; enough to run all day without the window.
- **Export** of a set to a file, as Horizon's Save to File.
- No play-along: it is for listening only. No MIDI input, no keyboard on screen.

## Phases

1. **Plan and name.** This document; a UI mock; the name.
2. **Lead and arranger** on the Keys part: heads and solos for piano, vibes, guitar and organ in
   the jazz styles, with the band renders unchanged when off (null test).
   - [x] Done 2026-11-13: `band/BandLead`, set by `BandSettings::lead` (Two hands: tune and solos
     in the right hand, shells in the left; Line: one line, for vibes, guitar or organ) and `seed`.
     - The head is written once per chart and seed from a one-bar motif (repeated, moved in
       sequence, varied, ending each phrase on a long note), and phrases over the same chords as an
       earlier one play it again, so an AABA chart gets an AABA tune. It comes back note for note on
       the last chorus, in any key, and the tag plays its last four bars.
     - Solos are phrases with rests between, stepping through the chord's scale, landing on chord
       tones on strong beats, approaching a new chord by a half step in jazz, answering an earlier
       phrase's motif now and then, and building over the choruses within Busy.
     - Idioms by style family: jazz (ninths, chromatic approaches, behind the beat), Latin
       (syncopation), blues (the home key's blues scale), and pentatonic for pop, rock, soul and folk.
     - Pleasant by construction: the right hand stays between C4 and C6 and a line between G3 and
       B♭5, velocities stay at or under 0.8, a quiet solo rests about half the time, and the guitar
       comps 1.4 dB softer under a soloist.
     - `hk_render --band … --lead two|line --seed N --choruses N [--intro] [--tag] [--keys-db DB]`.
     - Checked: `TestLead` (head in equals head out and tag, seeds, transposition, downbeats on chord
       tones in five styles and four seeds, register and level in every style, rests, the engine
       hand-off); band and dream renders with the lead off are byte for byte as before.
     - Found on the way: the engine never passed Intro and Tag on to the band, so the Band page's
       controls did nothing. Fixed with the lead's settings.
     - Not yet: solos passed between players and trading fours (they need a second soloist, the
       `HK_PART_BAND_LEAD` part), and a lead louder in the mix: in `hk_render`'s default mix the
       soloist sits 6 to 8 dB under the band, so the app's mix must bring it up.
3. **Tune generator and set player**: forms, reharmonisation, the energy arc, segues, the memory.
   `hk_render` gains `--set` to render hours of a station.
4. **Pleasantness checks**: the loudness, brightness and surprise measurements below, tuned until
   every station passes.
5. **Styles**: Latin, then African, then Caribbean and world fusion, then indie. Checked by players.
6. **The app**: stations, now playing, steering, the menu bar player, export.
7. **Instruments and parts**: steel pan, kora, talking drum, the Lead part; then the wind model.

## Checks

- `hk_tests` stays green; the band's tests check every new pattern fits its bar; the null test
  proves the band and Dream render as before with the new roles off.
- **Determinism**: two renders of the same station and seed are identical.
- **Pleasant**: over a four-hour render of each station, short-term loudness stays within ±1.5 dB
  of its median after the first minute, no onset rises more than a set margin over the second
  before it, the spectral centroid stays under the station's ceiling, and there is no silence
  between tunes.
- **Varied**: over four hours, no two tunes share form, key and tempo band; no solo phrase of a
  bar or more repeats exactly; chroma and rhythm self-similarity between any two ten-minute windows
  stays under a threshold. Run as `tools/analysis/` scripts on `hk_render --set` output.
- `hk_bench` and `scripts/stress_realtime.sh` with the full group playing and the lead soloing.

## Decided

With the user on 2026-11-13:

- **A separate app**, its own target on `DreamKit`, not a mode of Horizon or Hammerklavier.
- **Listening only.** No play-along in this app; playing with a band stays Hammerklavier's.
- **The first release ships without horns.** The groups lead with vibes, piano, guitar, organ,
  electric piano and mallets; horns come with the wind model.

## Open questions

- The name.
- Who checks each tradition: Latin, West and Central African, Ethiopian, Caribbean players.
- When to start the wind model, and its reference recordings and licences.
- Whether Hammerklavier's Band gets the soloist and the new styles at once.

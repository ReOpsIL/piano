# UI plan: layout and graphics

Written 2026-11-07 from screenshots of every page of the running app (1360 × 860 window), with
drums, piano, electric piano, organ and synth patches loaded, and of the library. Particles,
modal, guitar, the Stage view and the "…" menu were not captured yet.

The theme itself stays: warm graphite, one amber accent that means "sounding", engraved small
caps, raised cards and recessed wells. What needs work is how the window is divided up, the
consistency of the controls, and a set of small defects.

## What the screenshots show

### Layout

1. **The page area moves.** The spectrum takes whatever height is left (48–300 pt) and the
   parameter cards take what they need, so the tab bar sits at a different height on every page:
   y = 341 on Effects, 452 on Sound, 478 on Macros. The pedals and keyboard move with it. A
   player reaching for a tab or a pedal button cannot rely on where it was.
2. **The spectrum is the largest thing on screen and usually shows nothing.** It fills a quarter
   to a third of the window, and is empty whenever nothing sounds. Its chord readout keeps the last
   chord in grey ("D – F♯", "C") long after the keys are up.
3. **The tabs mix four kinds of thing.** Macros (playing), Sound, Body and Mod & Voices (the
   patch), Arp & Tempo (the part's performer plus the global tempo), Effects & Room and Ambience
   (the patch), Band (global, nothing to do with the patch) and Keyboard & Tuning (setup). The set
   changes with the instrument (seven or eight tabs), so tabs shift sideways too.
4. **Three tempos.** The transport shows 120, Arp & Tempo has a Tempo knob, and the Band page
   has its own Tempo (104 in the screenshot). Which one rules is not visible.
5. **The transport row is a row of riddles.** DEMOS, 120, a metronome glyph, a snowflake, a loop
   glyph, WAV / AAC / MIDI, the time, record, play and "…" all sit at the right of the tab bar
   with no labels.
6. **The parts take two rows even with one part.** Four part cards and the range row (Level,
   Pan, Transpose, Lowest, Highest, Softest, Hardest) are always open, though most patches use
   Main alone.
7. **The pedal row ignores the instrument.** Drums, synth and electric piano show Una Corda,
   Sostenuto and Sustain. The Morph strip is shown greyed out when Coupled is off.
8. **The keyboard hints are cut off**: "A … ; PLAY space SUSTAIN M MORPH", in 8 pt.

### Cards and controls

9. **Cards stretch to fill their row, however little they hold.** Drums' Keyboard card is one
   knob across the full width. Organ's Tempo card is one knob across the full width. The electric
   piano's Rotary, the synth's Voices and the piano's Action are a few controls in a full-width
   card. Meanwhile the Band page packs five rows into one well.
10. **Four ways to choose one of several.** Segmented pills (Hammer / Plectrum), a "◇ Rock"
    stepper (Kit, Scene), toggles with an LED (Arpeggiator, Hold) and the Band page's capsule
    menus. Each is fine on its own; together they read as four different designers.
11. **Labels shrink to fit.** "Velocity Curve", "Unison Width", "String Length" and
    "Inharmonicity" are drawn smaller than their neighbours because they are squeezed.
12. **Macros look empty.** Four wells with a single amber line each and no value readout. They are
    the controls meant for playing live, and they look like placeholders.

### Header, library, band

13. The preset name is cut short ("Concert Grand Brig…") while the header has room.
14. **Library filter chips are truncated** to an icon and "…": none of the eight instrument names
    can be read.
15. **Half the library categories have a generic folder icon** (Combo & Pipe Organs, Synthesizers,
    Poly Synths, Bass & Leads and the rest) while the first six have their own.
16. **Search stays inside the chosen category.** Typing "Concert Grand" while Drums is selected
    says "Nothing matches" and offers a link to 11 matches in All Presets.
17. **The Band page** truncates sound names ("Gut String B…") and uses its own flat well and
    capsule menus instead of the cards every other page uses.
18. **Text contrast.** `textTertiary` is about 3 : 1 on the background, used at 9 pt for captions,
    tags and hints.

### Accessibility (found while driving the app)

19. The page tabs, the part cards and the library rows have no accessibility labels.
20. **A library row's accessibility action toggles its favourite star** instead of choosing the
    sound. VoiceOver users (and UI tests) star sounds when they mean to pick them.

## Plan

Each step leaves the app working and is checked with screenshots of every page (step 0 makes
that repeatable). Steps 1 and 2 need no design decision; steps 3–5 depend on the questions at the
end.

### Step 0: a screenshot harness (S) — done

`scripts/screenshots.sh` starts a muted debug copy of the app in the background for each shot,
with the `HK_*` hooks of `DebugLaunchOptions.swift` (preset, page, library, stage) and a scratch
settings folder, captures its window by process id and quits it. It never touches a copy of the
app that is already open. Shots go to `build/screenshots/`.

### Step 1: fixes that need no decision (S–M) — done

- Contrast: `textTertiary` 0.38 → 0.50 (about 4.6 : 1). Captions 9 → 10 pt.
- Library: instrument chips icon-only with tooltips (or names on a second row); an icon for every
  category; search covers all presets, with the category shown as a filter you can turn on.
- Header: the preset pill takes the free width before truncating.
- Labels: no shrink-to-fit. Knob cells take the width of their label, or the label wraps to two
  lines.
- Chord readout fades out a second or two after the keys are released.
- Pedal row by instrument: sustain only for drums, synth, particles and electric piano; the Morph
  strip appears only when a second part is on.
- Keyboard hints: either full size or behind a "?" popover.
- Band page: sound menus wide enough for the longest name in their list.
- Accessibility: labels on tabs, part cards and library rows; the row's action chooses the sound
  and the star is its own element.

### Step 2: a fixed frame (M) — done

Divide the window into regions of fixed height, so nothing moves when the page changes:

| Region | Height | Notes |
|---|---|---|
| Header | 52 | as now |
| Parts | 44, or 92 open | one line of part cards; the range row opens with the selected card |
| Visualiser | 72 | a strip: spectrum and chord. Taller only on request |
| Workspace | the rest | the page; scrolls inside itself if a page is taller |
| Performance bar | 44 | pedals or rotary, morph, octave, velocity |
| Keyboard | 120–188 | as now |

The tab bar sits at the top of the workspace and never moves.

### Step 3: one tempo (S) — done; modes dropped

Modes were proposed here and turned down (see Decisions). What remains: the band and the
arpeggiators share the patch tempo, shown once in the transport; the Tempo card leaves the Arp
page and the Band page's Tempo field drives the same value.

### Step 4: cards that pack (M) — done

- `CardFlowLayout` sizes each card to its content and lets cards share a row, instead of
  stretching one card to the full width. A card with one or two controls joins its neighbour
  (Tempo with the Arpeggiator, Rotary with the Amp).
- One way to choose: segmented pills for five or fewer short options, a menu for more. The
  "◇ Rock" stepper and the capsule menus become one of those two.
- Macros become four large knobs or faders with names and values, sized for the Play mode.

### Step 5: the Band page in cards (M) — done

- **Transport**: Play, Style, Chart, Key, Tempo, Balance.
- **Chart**: the bars, and Edit chords.
- **Players**: four strips, each with in/out, sound and level.
- **Practice**, closed by default: Count-in, Choruses, Climb, Keys cycle, Busy, Feel, Swing, and
  the chord and scale marks on the keyboard.

### Verification for every step

- `swift build`, `swift test`, and the screenshot harness over every page. Compare before and
  after for each page at 1360 × 860 and at the minimum window size.
- A run with VoiceOver over the tabs, part cards and library.
- `hk_tests` is unaffected (no engine change), except if the tempo becomes one shared value
  (question 3).

## What changed from the plan

- The parts row keeps its two lines; with the spectrum gone the page has the room.
- The visualiser is not a strip above the page but fills the space under the cards, so turning
  it on never moves the tabs.
- The "◇" stepper choices (Kit, Scene, guitar type) are left as they are: they hold more
  options than a row of segments can, which is the rule the cards already follow.
- The take formats (WAV, AAC, MIDI) moved into the takes menu, which made room for the tempo
  readout and the spectrum button.
- The Macros tab is gone. Each sound page (Sound, Body or Mod & Voices, Effects & Room) has its
  own strip of four sliders above its cards, connected only to knobs on that page. Hovering a
  slider draws lines to its knobs and rings them with their values. The ring beside a slider's
  name drags out a new connection; its name opens an editor to rename it, set how far and which
  way it moves each knob, or disconnect one. The sliders of an instrument save as a named set
  (connections, names and positions) that works on every patch of that instrument; the Default
  set is the factory one. The stage view shows every page's sliders. On Effects & Room the
  spectrum gives way before the controls would scroll.

## Decisions (2026-11-07)

1. **No modes.** Keep one row of tabs; fix the frame (step 2) and the cards (step 4). Step 3 is
   dropped, apart from tempo.
2. **The spectrum is hidden by default.** It was a nice first impression but does not help while
   playing. A button shows it, and the Effects & Room page shows it on its own, since that is where
   the EQ and tone controls are. It sits in the space under the cards, so the tabs never move.
   The chord name, which does help while playing, moves to the performance bar.
3. **One tempo.** The band and the arpeggiators share it. It is shown once, in the transport.

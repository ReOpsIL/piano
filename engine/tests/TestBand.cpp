/**
 * @file TestBand.cpp
 * @brief The backing band: charts, guitar grips, styles, and how it plays through the engine.
 */
#include "TestFramework.h"

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "band/Band.h"
#include "core/Engine.h"
#include "core/MidiFile.h"
#include "core/Presets.h"
#include "hk_engine.h"
#include "instruments/drums/DrumKit.h"

namespace {

/** Everything the band sends, with the block it came in. */
struct Recorder final : hk::Band::Sink {
    struct Note {
        int32_t player, midi, block;
        float velocity;
    };
    std::vector<Note> notes;
    std::array<std::array<bool, 128>, hk::Band::kPlayers> down{};
    int32_t block = 0;
    int32_t offsWithoutOn = 0;

    void noteOn(int32_t player, int32_t midi, float velocity) noexcept override {
        notes.push_back({player, midi, block, velocity});
        down[static_cast<size_t>(player)][static_cast<size_t>(midi)] = true;
    }
    void noteOff(int32_t player, int32_t midi) noexcept override {
        if (!down[static_cast<size_t>(player)][static_cast<size_t>(midi)]) ++offsWithoutOn;
        down[static_cast<size_t>(player)][static_cast<size_t>(midi)] = false;
    }
    int32_t held() const {
        int32_t count = 0;
        for (const auto& player : down) count += static_cast<int32_t>(std::count(player.begin(), player.end(), true));
        return count;
    }
};

/** Plays `beats` beats of a style at 120 bpm, one block at a time. */
void run(hk::Band& band, hk::BandChart& chart, hk::BandSettings settings, double beats, Recorder& out) {
    const double step = 64.0 / 48000.0 * 2.0;  // beats per block at 120
    for (double beat = 0.0; beat < beats; beat += step) {
        band.tick(beat, 120.0f, &chart, settings, out);
        ++out.block;
    }
}

int32_t styleIndex(const char* name) {
    const auto styles = hk::bandStyles();
    for (size_t i = 0; i < styles.size(); ++i) {
        if (std::string(styles[i].name) == name) return static_cast<int32_t>(i);
    }
    return -1;
}

}  // namespace

// ---- Charts --------------------------------------------------------------------------------------

TEST_CASE("band: chord symbols read as the right chord") {
    hk::BandChord chord;
    CHECK(hk::parseChord("Cmaj7", 0, chord) && chord.root == 0 && chord.kind == hk::ChordKind::Maj7);
    CHECK(hk::parseChord("F#m7b5", 0, chord) && chord.root == 6 && chord.kind == hk::ChordKind::HalfDim);
    CHECK(hk::parseChord("Bb7", 0, chord) && chord.root == 10 && chord.kind == hk::ChordKind::Dom7);
    CHECK(hk::parseChord("Ab13", 0, chord) && chord.root == 8 && chord.kind == hk::ChordKind::Dom13);
    CHECK(hk::parseChord("G7sus", 0, chord) && chord.kind == hk::ChordKind::Dom7Sus4);
    CHECK(hk::parseChord("C/E", 0, chord) && chord.root == 0 && chord.bass == 4);
    CHECK(hk::parseChord("Fdim7", 0, chord) && chord.kind == hk::ChordKind::Dim7);
    CHECK(!hk::parseChord("H7", 0, chord));
    CHECK(!hk::parseChord("Cwhat", 0, chord));
    CHECK(!hk::parseChord("C/", 0, chord));
    std::string name;
    CHECK(hk::parseChord("Dm7", 3, chord, &name) && name == "Fm7" && chord.root == 5);
    CHECK(hk::parseChord("C/E", 2, chord, &name) && name == "D/F#");
    CHECK(hk::parseChord("C", -1, chord, &name) && name == "B");
}

TEST_CASE("band: a chart splits bars evenly, and reads back the same") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Dm7 G7 | Cmaj7 | % | C . . G7", 0, chart));
    CHECK(chart.bars == 4);
    CHECK(chart.count == 6);
    CHECK(chart.slots[1].bar == 0 && chart.slots[1].position == 0.5f);
    CHECK(chart.slots[3].bar == 2 && chart.slots[3].chord.kind == hk::ChordKind::Maj7);
    CHECK(chart.slots[5].bar == 3 && chart.slots[5].position == 0.75f);
    const std::string text = hk::chartText(chart);
    CHECK(text == "Dm7 G7 | Cmaj7 | Cmaj7 | C . . G7");
    hk::BandChart again;
    CHECK(hk::parseChart(text, 0, again) && again.count == chart.count && again.bars == chart.bars);

    CHECK(hk::parseChart("Dm7 G7 C", 0, chart));  // no bar lines: a bar each
    CHECK(chart.bars == 3);
    CHECK(hk::parseChart("Am | | G", 0, chart));  // an empty bar holds the chord
    CHECK(chart.bars == 3 && chart.count == 2 && chart.slots[1].bar == 2);
    CHECK(!hk::parseChart("Dm7 | nonsense", 0, chart));
    CHECK(!hk::parseChart("   ", 0, chart));
}

TEST_CASE("band: a chart reads back the same wherever its chords fall in a bar") {
    // Five to a bar, a chord on the last sixteenth, thirds beside a half, sevenths: the text must
    // find a grid every chord of the bar sits on, or the chart the app reads back has lost some.
    for (const char* text : {"C D E F G | Am", "C . . . . . . . . . . . . . . G | F", "C . G F . . | Dm",
                             "C . . . . . G | F", "C . . . . G . . . . F . | Dm"}) {
        hk::BandChart chart, again;
        CHECK(hk::parseChart(text, 0, chart));
        CHECK(hk::parseChart(hk::chartText(chart), 0, again));
        CHECK(again.count == chart.count && again.bars == chart.bars);
        for (int32_t s = 0; s < std::min(chart.count, again.count); ++s) {
            const hk::BandChart::Slot& a = chart.slots[static_cast<size_t>(s)];
            const hk::BandChart::Slot& b = again.slots[static_cast<size_t>(s)];
            CHECK(a.bar == b.bar && a.position == b.position && a.chord == b.chord);
        }
    }
}

TEST_CASE("band: a bar line that closes a chart adds no bar") {
    hk::BandChart chart;
    CHECK(hk::parseChart("C | G |", 0, chart) && chart.bars == 2);
    CHECK(hk::parseChart("| C | G |  \n", 0, chart) && chart.bars == 2 && chart.count == 2);
    CHECK(hk::parseChart("C | G | |", 0, chart) && chart.bars == 2);
    // A bar that holds is still a bar: an empty one between chords, or a dot or a repeat at the end.
    CHECK(hk::parseChart("C | | G |", 0, chart) && chart.bars == 3 && chart.slots[1].bar == 2);
    CHECK(hk::parseChart("C | G | .", 0, chart) && chart.bars == 3);
    CHECK(hk::parseChart("C | G | % |", 0, chart) && chart.bars == 3 && chart.count == 3);
    CHECK(hk::chartText(chart) == "C | G | G");
}

TEST_CASE("band: every progression can be read, in every key") {
    for (const hk::BandProgression& progression : hk::bandProgressions()) {
        for (int32_t key = 0; key < 12; ++key) {
            hk::BandChart chart;
            CHECK(hk::parseChart(progression.chart, key, chart));
            CHECK(chart.bars >= 2);
        }
    }
}

TEST_CASE("band: a held chord reads as what it is") {
    const auto classes = [](std::initializer_list<int32_t> notes) {
        uint32_t mask = 0;
        for (const int32_t note : notes) mask |= 1u << (note % 12);
        return mask;
    };
    CHECK(hk::chordKindOf(classes({0, 4, 7}), 0) == hk::ChordKind::Major);
    CHECK(hk::chordKindOf(classes({0, 3, 7}), 0) == hk::ChordKind::Minor);
    CHECK(hk::chordKindOf(classes({2, 5, 9, 0}), 2) == hk::ChordKind::Min7);
    CHECK(hk::chordKindOf(classes({7, 11, 2, 5}), 7) == hk::ChordKind::Dom7);
    CHECK(hk::chordKindOf(classes({0, 4, 11}), 0) == hk::ChordKind::Maj7);
    CHECK(hk::chordKindOf(classes({2, 5, 8, 0}), 2) == hk::ChordKind::HalfDim);
    CHECK(hk::chordKindOf(classes({0, 3, 6, 9}), 0) == hk::ChordKind::Dim7);
}

// ---- Grips ---------------------------------------------------------------------------------------

TEST_CASE("band: every grip is a chord a hand can make") {
    constexpr std::array<int32_t, 6> kOpen = {40, 45, 50, 55, 59, 64};
    constexpr std::array<hk::GripFamily, 4> kFamilies = {hk::GripFamily::Open, hk::GripFamily::Barre, hk::GripFamily::Jazz,
                                                         hk::GripFamily::Shell};
    int32_t tested = 0;
    for (const hk::GripFamily family : kFamilies) {
        for (int32_t kind = 0; kind < static_cast<int32_t>(hk::ChordKind::Count); ++kind) {
            for (int32_t root = 0; root < 12; ++root) {
                for (const int32_t hand : {2, 5, 9}) {
                    const hk::BandChord chord{root, root, static_cast<hk::ChordKind>(kind)};
                    const hk::GuitarVoicing v = hk::voiceChord(chord, family, hand);
                    const hk::ChordTones tones = hk::chordTones(chord.kind);
                    const std::set<int32_t> allowed = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
                    CHECK(v.count() >= (family == hk::GripFamily::Shell ? 2 : 3));

                    // Every note is on its string, and the fretted ones fall within a hand's span.
                    int32_t low = 99, high = -1;
                    bool third = false;
                    for (size_t s = 0; s < 6; ++s) {
                        const int32_t note = v.notes[s];
                        if (note < 0) continue;
                        const int32_t fret = note - kOpen[s];
                        CHECK(fret >= 0 && fret <= 17);
                        if (fret > 0) {
                            low = std::min(low, fret);
                            high = std::max(high, fret);
                        }
                        third = third || (note - root + 120) % 12 == tones.third;
                    }
                    if (high > 0) CHECK(high - low <= 5);
                    // It says what kind of chord it is: the root, and the third in all but the sparest.
                    CHECK((v.notes[static_cast<size_t>(v.bassString)] - root + 120) % 12 == 0 ||
                          family == hk::GripFamily::Shell);
                    if (family != hk::GripFamily::Shell) CHECK(third);
                    ++tested;
                }
            }
        }
    }
    CHECK(tested > 1000);
}

TEST_CASE("band: the hand stays near where it is") {
    hk::BandChord chord;
    CHECK(hk::parseChord("G7", 0, chord));
    CHECK(hk::voiceChord(chord, hk::GripFamily::Barre, 3).fret == 3);    // on the E string
    CHECK(hk::voiceChord(chord, hk::GripFamily::Barre, 10).fret == 10);  // up on the A string
    // The open family reaches for the shape with open strings, wherever the hand was.
    const hk::GuitarVoicing open = hk::voiceChord(chord, hk::GripFamily::Open, 9);
    CHECK(open.notes[3] == 55 && open.notes[4] == 59);
}

// ---- Styles --------------------------------------------------------------------------------------

TEST_CASE("band: every pattern fits its bar and uses only known moves") {
    const std::string guitar = ".DdUuCcXxTAPefg123456";
    const std::string bass = ".RFLO3567a";
    for (const hk::BandStyle& style : hk::bandStyles()) {
        const size_t steps = static_cast<size_t>(style.beatsPerBar * style.stepsPerBeat);
        const auto check = [&](const char* pattern, const std::string& known) {
            std::string text(pattern);
            size_t start = 0;
            while (start <= text.size()) {
                size_t end = text.find('|', start);
                if (end == std::string::npos) end = text.size();
                if (end - start != steps) std::printf("    %s: '%s'\n", style.name, pattern);
                CHECK(end - start == steps);
                for (size_t i = start; i < end; ++i) CHECK(known.find(text[i]) != std::string::npos);
                start = end + 1;
            }
        };
        CHECK(!style.comp.empty());
        for (const char* pattern : style.comp) check(pattern, guitar);
        for (const char* pattern : style.bassPatterns) check(pattern, bass);
        CHECK(style.bass != hk::BassLine::Pattern || !style.bassPatterns.empty());
        const auto lane = [&](const char* text, const char* known) {
            if (text == nullptr) return;
            if (std::string(text).size() != steps) std::printf("    %s: drum lane '%s'\n", style.name, text);
            CHECK(std::string(text).size() == steps);
            for (const char* c = text; *c != '\0'; ++c) CHECK(std::string(known).find(*c) != std::string::npos);
        };
        for (const hk::DrumBar& bar : style.drums) {
            lane(bar.time, ".XxoOW");
            lane(bar.foot, ".x");
            lane(bar.snare, ".Xxorsc");
            lane(bar.kick, ".Xxo");
            lane(bar.perc, ".cbhlmgjstk");
        }
        if (style.drumPairs) CHECK(style.drums.size() % 2 == 0);
        for (const char* pattern : style.keys) check(pattern, ".Cc");
        for (const char* preset : {style.guitarPreset, style.bassPreset, style.drumPreset, style.keysPreset}) {
            if (hk::findPreset(preset) < 0) std::printf("    %s: no patch '%s'\n", style.name, preset);
            CHECK(hk::findPreset(preset) >= 0);
        }
        bool known = false;
        for (const hk::BandProgression& progression : hk::bandProgressions()) {
            known = known || std::string(progression.name) == style.progression;
        }
        CHECK(known);
    }
}

TEST_CASE("band: every style plays every bar, holds nothing back, and ends clean") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Dm7 G7 | Cmaj7 | Am7 D7 | Gm7 C7", 0, chart));
    const auto styles = hk::bandStyles();
    for (size_t i = 0; i < styles.size(); ++i) {
        hk::Band band;
        Recorder out;
        hk::BandSettings settings;
        settings.style = static_cast<int32_t>(i);
        band.start(0.0);
        run(band, chart, settings, 32.0, out);
        CHECK(!out.notes.empty());
        bool guitar = false, bass = false;
        for (const Recorder::Note& note : out.notes) {
            guitar = guitar || note.player == hk::Band::kGuitar;
            bass = bass || note.player == hk::Band::kBass;
            CHECK(note.midi >= 28 && note.midi <= 90);
            CHECK(note.velocity > 0.0f && note.velocity <= 1.0f);
        }
        CHECK(guitar);
        CHECK(bass == (styles[i].bass != hk::BassLine::None));
        bool drums = false, keys = false;
        for (const Recorder::Note& note : out.notes) {
            drums = drums || note.player == hk::Band::kDrums;
            keys = keys || note.player == hk::Band::kKeys;
        }
        CHECK(drums == !styles[i].drums.empty());
        CHECK(keys == !styles[i].keys.empty());
        band.stop(out);
        CHECK(out.held() == 0);
        CHECK(out.offsWithoutOn == 0);
        CHECK(!band.playing());
    }
}

TEST_CASE("band: a walking bass moves on every beat and lands on each chord's root") {
    hk::BandChart chart;
    CHECK(hk::parseChart("C7 | F7 | G7 | C7", 0, chart));
    hk::Band band;
    Recorder out;
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    settings.busy = 0.0f;
    settings.feel = 0.0f;
    band.start(0.0);
    run(band, chart, settings, 64.0, out);

    std::vector<int32_t> line;
    for (const Recorder::Note& note : out.notes) {
        if (note.player == hk::Band::kBass) line.push_back(note.midi);
    }
    CHECK(line.size() >= 60);
    const std::array<int32_t, 4> roots = {0, 5, 7, 0};
    for (size_t i = 0; i + 4 < line.size(); i += 4) CHECK(line[i] % 12 == roots[(i / 4) % 4]);
    int32_t repeats = 0;
    for (size_t i = 1; i < line.size(); ++i) {
        repeats += line[i] == line[i - 1] ? 1 : 0;
        CHECK(std::abs(line[i] - line[i - 1]) <= 14);
    }
    CHECK(repeats <= static_cast<int32_t>(line.size()) / 10);
}

TEST_CASE("band: every progression's style exists, and no name is used twice") {
    std::set<std::string> names;
    for (const hk::BandProgression& progression : hk::bandProgressions()) {
        CHECK(styleIndex(progression.style) >= 0);
        CHECK(names.insert(progression.name).second);
    }
    names.clear();
    for (const hk::BandStyle& style : hk::bandStyles()) CHECK(names.insert(style.name).second);
}

TEST_CASE("band: a muted player is silent, and the others carry on") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Dm7 | G7 | Cmaj7 | Cmaj7", 0, chart));
    hk::Band band;
    Recorder out;
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    settings.muted = 1u << hk::Band::kBass | 1u << hk::Band::kDrums;
    band.start(0.0);
    run(band, chart, settings, 16.0, out);
    bool guitar = false;
    for (const Recorder::Note& note : out.notes) {
        CHECK(note.player != hk::Band::kBass && note.player != hk::Band::kDrums);
        guitar = guitar || note.player == hk::Band::kGuitar;
    }
    CHECK(guitar);
}

TEST_CASE("band: it counts in, goes round a loop, and ends after its choruses") {
    hk::BandChart chart;
    CHECK(hk::parseChart("C7 | F7 | G7 | C7", 0, chart));
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");

    {
        hk::Band band;
        Recorder out;
        settings.countIn = 1;
        band.start(0.0);
        run(band, chart, settings, 3.5, out);
        for (const Recorder::Note& note : out.notes) CHECK(note.player == hk::Band::kDrums && note.midi == 37);
        CHECK(band.countingIn());
        settings.countIn = 0;
    }
    {
        hk::Band band;
        Recorder out;
        settings.loopFirst = 1;
        settings.loopLast = 2;
        band.start(0.0);
        const double step = 64.0 / 48000.0 * 2.0;
        std::set<int32_t> bars;
        for (double beat = 0.0; beat < 40.0; beat += step) {
            band.tick(beat, 120.0f, &chart, settings, out);
            bars.insert(band.bar());
        }
        CHECK(bars.count(3) == 0);
        CHECK(band.pass() >= 3);
        settings.loopFirst = settings.loopLast = -1;
    }
    {
        hk::Band band;
        Recorder out;
        settings.choruses = 2;
        band.start(0.0);
        const double step = 64.0 / 48000.0 * 2.0;
        for (double beat = 0.0; beat < 60.0 && band.playing(); beat += step) band.tick(beat, 120.0f, &chart, settings, out);
        CHECK(!band.playing());
        CHECK(band.pass() == 2);
    }
}

TEST_CASE("band: a piano voicing stays in the middle of the keyboard and moves little") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Dm7 | G7 | Cmaj7 | Am7", 0, chart));
    hk::Band band;
    Recorder out;
    hk::BandSettings settings;
    settings.style = styleIndex("Brush Swing");
    settings.busy = 1.0f;
    band.start(0.0);
    run(band, chart, settings, 32.0, out);
    int32_t count = 0;
    for (const Recorder::Note& note : out.notes) {
        if (note.player != hk::Band::kKeys) continue;
        CHECK(note.midi >= 48 && note.midi <= 79);
        ++count;
    }
    CHECK(count >= 4);
}

TEST_CASE("band: an ending plays home and stops") {
    hk::BandChart chart;
    CHECK(hk::parseChart("F7 | Bb7", 0, chart));
    hk::Band band;
    Recorder out;
    hk::BandSettings settings;
    band.start(0.0);
    run(band, chart, settings, 6.5, out);
    band.end();
    CHECK(band.ending());
    const size_t before = out.notes.size();
    const double step = 64.0 / 48000.0 * 2.0;
    for (double beat = 6.5; beat < 20.0; beat += step) band.tick(beat, 120.0f, &chart, settings, out);
    CHECK(!band.playing());
    CHECK(out.held() == 0);
    CHECK(out.notes.size() > before);
    int32_t lastBass = -1;
    for (const Recorder::Note& note : out.notes) {
        if (note.player == hk::Band::kBass) lastBass = note.midi;
    }
    CHECK(lastBass % 12 == 5);
}

namespace {

/** The bars the band shows, each once as it is reached, until it stops or `beats` run out. */
std::vector<int32_t> barsPlayed(hk::BandChart& chart, const hk::BandSettings& settings, double beats,
                                double endAt = -1.0, int32_t* passes = nullptr) {
    hk::Band band;
    Recorder out;
    band.start(0.0);
    std::vector<int32_t> bars;
    int32_t shown = -1;
    bool counting = true;
    const double step = 64.0 / 48000.0 * 2.0;
    for (double beat = 0.0; beat < beats && band.playing(); beat += step) {
        if (endAt >= 0.0 && beat >= endAt && !band.ending()) band.end();
        band.tick(beat, 120.0f, &chart, settings, out);
        if (band.countingIn()) continue;
        if (band.bar() != shown || counting) {
            shown = band.bar();
            bars.push_back(shown);
        }
        counting = false;
    }
    if (!band.playing()) CHECK(out.held() == 0);
    if (passes != nullptr) *passes = band.pass();
    std::printf("    bars:");
    for (const int32_t bar : bars) std::printf(" %d", bar);
    std::printf("%s\n", band.playing() ? " (playing)" : "");
    return bars;
}

}  // namespace

TEST_CASE("band: an intro plays the last four bars first, and is not a time round") {
    hk::BandChart chart;
    CHECK(hk::parseChart("C7 | F7 | C7 | C7 | F7 | F7 | G7 | C7", 0, chart));
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    settings.intro = 1;
    settings.choruses = 1;
    int32_t passes = 0;
    const std::vector<int32_t> bars = barsPlayed(chart, settings, 80.0, -1.0, &passes);
    CHECK(bars.size() >= 12);
    if (bars.size() >= 12) {
        CHECK((std::vector<int32_t>(bars.begin(), bars.begin() + 12) ==
               std::vector<int32_t>{4, 5, 6, 7, 0, 1, 2, 3, 4, 5, 6, 7}));
    }
    CHECK(passes == 1);

    // Too short a chart, or a lesson, and it starts on the first bar as before.
    hk::BandChart shortChart;
    CHECK(hk::parseChart("C7 | F7 | G7 | C7", 0, shortChart));
    CHECK(barsPlayed(shortChart, settings, 4.0).front() == 0);
    settings.compVoicing = hk::CompVoicing::Shells;
    CHECK(barsPlayed(chart, settings, 4.0).front() == 0);
}

TEST_CASE("band: a tag plays the last four bars twice more, then the last chord") {
    hk::BandChart chart;
    CHECK(hk::parseChart("C7 | F7 | C7 | C7 | F7 | F7 | G7 | C7", 0, chart));
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    settings.ending = 1;
    settings.choruses = 1;
    int32_t passes = 0;
    const std::vector<int32_t> bars = barsPlayed(chart, settings, 120.0, -1.0, &passes);
    // The last chord, on the top, is not a bar of its own.
    CHECK((bars == std::vector<int32_t>{0, 1, 2, 3, 4, 5, 6, 7, 4, 5, 6, 7, 4, 5, 6, 7}));
    CHECK(passes == 1);

    // Ended by hand halfway through: the time round is finished first, then the tag.
    settings.choruses = 0;
    const std::vector<int32_t> byHand = barsPlayed(chart, settings, 120.0, 10.0);
    CHECK((byHand == std::vector<int32_t>{0, 1, 2, 3, 4, 5, 6, 7, 4, 5, 6, 7, 4, 5, 6, 7}));

    // Without a tag, End plays the last chord on the next bar, as before.
    settings.ending = 0;
    const std::vector<int32_t> plain = barsPlayed(chart, settings, 120.0, 10.0);
    CHECK(plain.size() <= 5);
}

TEST_CASE("band: a left hand takes over the chords, and gives them back") {
    hk::BandChart chart;
    CHECK(hk::parseChart("C7", 0, chart));
    hk::Band band;
    Recorder out;
    hk::BandSettings settings;
    settings.style = styleIndex("Bossa Nova");
    settings.followLeftHand = true;
    band.start(0.0);
    run(band, chart, settings, 4.0, out);

    // A minor from the left hand, as keys from A0: A2, C3, E3.
    for (const int32_t key : {36, 39, 43}) band.leftHand(key, true, settings);
    const size_t before = out.notes.size();
    const double step = 64.0 / 48000.0 * 2.0;
    for (double beat = 4.0; beat < 8.0; beat += step) band.tick(beat, 120.0f, &chart, settings, out);
    bool heardA = false;
    for (size_t i = before; i < out.notes.size(); ++i) {
        if (out.notes[i].player == hk::Band::kBass) heardA = heardA || out.notes[i].midi % 12 == 9 || out.notes[i].midi % 12 == 4;
    }
    CHECK(heardA);
    band.forgetLeftHand();
    band.stop(out);
}

TEST_CASE("band: the beat, the bar and the count-in shown are the ones sounding, to the end of the bar") {
    hk::BandChart chart;
    CHECK(hk::parseChart("C7 | F7 | G7 | C7", 0, chart));
    // Eighths, sixteenths, triplets, and three to the bar: the band works its last step out early in
    // each, and none may take what is shown into the next bar with it.
    for (const char* name : {"Swing Comp", "Funk", "Slow Blues", "Jazz Waltz"}) {
        hk::BandSettings settings;
        settings.style = styleIndex(name);
        settings.countIn = 1;
        const int32_t beats = hk::bandStyles()[static_cast<size_t>(settings.style)].beatsPerBar;
        hk::Band band;
        Recorder out;
        band.start(0.0);
        const double step = 64.0 / 48000.0 * 2.0;
        int32_t wrongBeat = 0, wrongBar = 0, wrongCount = 0, wrongStart = 0, checked = 0;
        for (double beat = 0.0; beat < 6.0 * beats; beat += step) {
            band.tick(beat, 120.0f, &chart, settings, out);
            const int32_t bar = static_cast<int32_t>(beat / beats);  // the count-in is the first
            const double into = beat - static_cast<double>(bar * beats);
            // Not within a block or two of a beat, where either side of it would do.
            if (into - std::floor(into) < 0.01 || into - std::floor(into) > 0.99) continue;
            wrongBeat += band.beat() != static_cast<int32_t>(into) ? 1 : 0;
            wrongCount += band.countingIn() != (bar == 0) ? 1 : 0;
            if (bar >= 1) wrongBar += band.bar() != (bar - 1) % 4 ? 1 : 0;
            hk::CompState state;
            band.compHits(beat, 0.0, nullptr, 0, state);
            wrongStart += std::abs(state.barStart - static_cast<double>(bar * beats)) > 1e-9 || state.beatsPerBar != beats ? 1 : 0;
            ++checked;
        }
        CHECK(checked > 1000);
        CHECK(wrongBeat == 0);
        CHECK(wrongBar == 0);
        CHECK(wrongCount == 0);
        CHECK(wrongStart == 0);
        band.stop(out);
    }
}

TEST_CASE("band: a loop past the end of the chart, or back to front, keeps to its bars and still gets its fill") {
    hk::BandChart chart;
    CHECK(hk::parseChart("C7 | F7 | G7 | C7", 0, chart));
    struct Loop {
        int32_t first, last;
        std::set<int32_t> bars;  ///< The bars it should go round.
    };
    // Set for a longer chart than this one, the loop is its last bar, or all of it; back to front,
    // it is the one bar it starts on.
    const std::vector<Loop> loops = {{9, -1, {3}}, {9, 12, {3}}, {0, 9, {0, 1, 2, 3}}, {2, 1, {2}}};
    for (const Loop& loop : loops) {
        hk::BandSettings settings;
        settings.style = styleIndex("Swing Comp");
        settings.busy = 1.0f;
        settings.loopFirst = loop.first;
        settings.loopLast = loop.last;
        hk::Band band;
        Recorder out;
        band.start(0.0);
        const double step = 64.0 / 48000.0 * 2.0;
        std::set<int32_t> bars;
        for (double beat = 0.0; beat < 64.0; beat += step) {
            band.tick(beat, 120.0f, &chart, settings, out);
            bars.insert(band.bar());
        }
        CHECK(bars == loop.bars);
        // The drummer fills into the top of the loop and lands on a crash, nine times in ten at
        // this Busy: over sixteen bars, a loop with no crash is a loop whose last bar was never found.
        const bool crash = std::any_of(out.notes.begin(), out.notes.end(), [](const Recorder::Note& note) {
            return note.player == hk::Band::kDrums && note.midi == hk::DrumKit::kCrash;
        });
        CHECK(crash);
        band.stop(out);
    }
}

// ---- Through the engine --------------------------------------------------------------------------

namespace {

double energy(hk::Engine& engine, int32_t blocks) {
    std::vector<float> l(256), r(256);
    double total = 0.0;
    for (int32_t i = 0; i < blocks; ++i) {
        engine.render(l.data(), r.data(), 256);
        for (const float x : l) total += x * x;
    }
    return total;
}

}  // namespace

TEST_CASE("band: it plays through the engine, and a change of patch leaves it playing") {
    hk::Engine engine(48000.0, 256);
    CHECK(engine.setBandChart("Dm7 | G7 | Cmaj7 | Cmaj7", 0));
    CHECK(engine.bandChart() == "Dm7 | G7 | Cmaj7 | Cmaj7");
    CHECK(engine.bandBars() == 4);
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    engine.setBandSettings(settings, 120.0f);
    engine.playBand();
    CHECK(energy(engine, 100) > 1e-3);
    CHECK(engine.bandPlaying());

    // Any patch: the band's parts stay on, and the tempo stays the band's.
    CHECK(engine.applyPreset(hk::findPreset("Frozen Grand")));
    energy(engine, 40);
    CHECK(engine.bandPlaying());
    CHECK(engine.partSettings(HK_PART_BAND_GUITAR).enabled);
    CHECK(energy(engine, 100) > 1e-3);

    engine.allNotesOff();  // the app sends this to end a held arpeggio
    energy(engine, 8);
    CHECK(engine.bandPlaying());

    engine.stopBand();
    energy(engine, 8);
    CHECK(!engine.bandPlaying());
    energy(engine, 1000);
    CHECK(energy(engine, 40) < 1e-4);
    CHECK(!engine.partSettings(HK_PART_BAND_GUITAR).enabled);
}

TEST_CASE("band: the sounds a style names are the kind of thing it needs") {
    const auto presets = hk::factoryPresets();
    for (const hk::BandStyle& style : hk::bandStyles()) {
        CHECK(std::string(presets[static_cast<size_t>(hk::findPreset(style.guitarPreset))].category) == "Guitars");
        CHECK(std::string(presets[static_cast<size_t>(hk::findPreset(style.bassPreset))].category) == "Basses");
        CHECK(std::string(presets[static_cast<size_t>(hk::findPreset(style.drumPreset))].category) == "Drums");
    }
}

TEST_CASE("band: the keyboard does not reach the band's parts") {
    hk::Engine engine(48000.0, 256);
    engine.applyPartPreset(HK_PART_BAND_GUITAR, hk::findPreset("Spanish Cedar"));
    hk::PartSettings s = engine.partSettings(HK_PART_BAND_GUITAR);
    s.enabled = true;
    engine.setPart(HK_PART_BAND_GUITAR, s);
    energy(engine, 4);
    engine.noteOn(60, 0.8f);
    energy(engine, 8);
    CHECK(engine.partStatus(HK_PART_BAND_GUITAR).activeVoices == 0);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices > 0);
}

TEST_CASE("band: the keys below the split steer it, and do not sound") {
    hk::Engine engine(48000.0, 256);
    CHECK(engine.setBandChart("C7", 0));
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    settings.followLeftHand = true;
    settings.splitMidi = 59;
    engine.setBandSettings(settings, 120.0f);
    engine.playBand();
    energy(engine, 8);
    engine.noteOn(48, 0.8f);
    energy(engine, 8);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 0);
    engine.noteOn(72, 0.8f);  // above the split, the right hand plays on
    energy(engine, 8);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices > 0);
    engine.noteOff(48);
    engine.stopBand();
    energy(engine, 8);
    engine.noteOff(72);
}

TEST_CASE("band: a chart that cannot be read changes nothing") {
    hk::Engine engine(48000.0, 256);
    CHECK(engine.setBandChart("C7 | F7", 2));
    CHECK(!engine.setBandChart("C7 | wrong", 0));
    CHECK(engine.bandChart() == "D7 | G7");
    CHECK(engine.bandBars() == 2);
}

TEST_CASE("band: the balance turns the keys or the band down, and leaves both alone at the centre") {
    // Each engine plays the same: a held note on the keys, with or without the band.
    const auto play = [](float balance, bool band, uint32_t muted) {
        hk::Engine engine(48000.0, 256);
        CHECK(engine.setBandChart("Cmaj7", 0));
        hk::BandSettings settings;
        settings.style = styleIndex("Swing Comp");
        settings.muted = muted;
        engine.setBandSettings(settings, 120.0f);
        engine.setBandBalance(balance);
        if (band) engine.playBand();
        energy(engine, 8);
        if (muted == 0xF) engine.noteOn(72, 0.8f);
        energy(engine, 40);  // past the glide
        return energy(engine, 40);
    };

    // Keys alone, the band playing silently: above 0 the keys give way, by 30 dB at the end.
    const double keys = play(0.0f, true, 0xF);
    CHECK(keys > 1e-4);
    const double keysDown = play(1.0f, true, 0xF) / keys;
    CHECK(keysDown > 0.5e-3);
    CHECK(keysDown < 2e-3);
    CHECK(play(-1.0f, true, 0xF) == keys);
    // With the band stopped, there is nothing to give way to.
    CHECK(play(1.0f, false, 0xF) == play(0.0f, false, 0xF));

    // The band alone: below 0 it gives way, above 0 it does not. The full band leans on the output
    // limiter, so it measures a few dB less than the 30 dB it is turned down.
    const double band = play(0.0f, true, 0);
    CHECK(band > 1e-4);
    CHECK(play(-1.0f, true, 0) / band < 5e-3);
    CHECK(play(1.0f, true, 0) == band);
}

TEST_CASE("band: a take records exactly what is heard, band and keys together") {
    hk::Engine engine(48000.0, 256);
    CHECK(engine.setBandChart("Dm7 | G7 | Cmaj7 | Cmaj7", 0));
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    settings.countIn = 1;
    engine.setBandSettings(settings, 120.0f);
    engine.setBandBalance(0.3f);
    engine.startCapture();
    engine.playBand();

    std::vector<float> heardL, heardR, takeL, takeR;
    std::vector<float> l(256), r(256), cl(4096), cr(4096);
    for (int32_t i = 0; i < 400; ++i) {
        if (i == 150) engine.noteOn(72, 0.8f);
        if (i == 250) engine.noteOff(72);
        engine.render(l.data(), r.data(), 256);
        heardL.insert(heardL.end(), l.begin(), l.end());
        heardR.insert(heardR.end(), r.begin(), r.end());
        for (int32_t n; (n = engine.capture().readAudio(cl.data(), cr.data(), 4096)) > 0;) {
            takeL.insert(takeL.end(), cl.begin(), cl.begin() + n);
            takeR.insert(takeR.end(), cr.begin(), cr.begin() + n);
        }
    }
    engine.stopCapture();
    CHECK(engine.capture().droppedFrames() == 0);
    // The take runs in whole blocks, so it can be ahead of what the callback has handed out.
    CHECK(takeL.size() >= heardL.size());
    if (takeL.size() < heardL.size()) return;
    double energy = 0.0;
    bool same = true;
    for (size_t n = 0; n < heardL.size(); ++n) {
        same = same && takeL[n] == heardL[n] && takeR[n] == heardR[n];
        energy += heardL[n] * heardL[n];
    }
    CHECK(energy > 1e-3);
    CHECK(same);
}

TEST_CASE("band: a MIDI take keeps each player on its own channel, and playback here plays the keys") {
    hk::Engine engine(48000.0, 256);
    CHECK(engine.setBandChart("C7 | F7", 0));
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    engine.setBandSettings(settings, 120.0f);
    engine.startCapture();
    engine.playBand();
    std::vector<hk::TimedMidi> take, chunk(4096);
    for (int32_t i = 0; i < 400; ++i) {
        if (i == 100) engine.noteOn(72, 0.8f);
        if (i == 200) engine.noteOff(72);
        energy(engine, 1);
        for (int32_t n; (n = engine.capture().readMidi(chunk.data(), 4096)) > 0;) take.insert(take.end(), chunk.begin(), chunk.begin() + n);
    }
    engine.stopCapture();

    std::set<int> channels;
    for (const hk::TimedMidi& m : take) {
        if ((m.status & 0xF0) == 0x90) channels.insert(m.status & 0x0F);
    }
    CHECK(channels.count(0) == 1);  // the keys
    CHECK(channels.count(1) == 1);  // guitar
    CHECK(channels.count(2) == 1);  // bass
    CHECK(channels.count(9) == 1);  // drums, as General MIDI has them
    CHECK(channels.count(3) == 1);  // piano

    // The file has the band in a track of its own. Played here, it is the keys alone.
    const std::vector<uint8_t> file = hk::encodeMidiFile(take.data(), take.size(), 48000.0);
    CHECK(file[9] == 1);   // format 1
    CHECK(file[11] == 2);  // two tracks
    std::vector<hk::TimedMessage> parsed;
    CHECK(hk::parseMidiFile(file.data(), file.size(), parsed));
    int keysNotes = 0;
    bool keysOnly = true;
    for (const hk::TimedMessage& m : parsed) {
        keysOnly = keysOnly && (m.status & 0x0F) == 0;
        keysNotes += (m.status & 0xF0) == 0x90 ? 1 : 0;
    }
    CHECK(keysOnly);
    CHECK(keysNotes == 1);
}

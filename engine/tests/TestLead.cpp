/**
 * @file TestLead.cpp
 * @brief The band's soloist: the head comes back as it was, solos leave room, everything stays in
 *        tune with the chart and in a pleasant register, and the engine passes the settings on.
 */
#include "TestFramework.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <set>
#include <string>
#include <vector>

#include "band/Band.h"
#include "core/Engine.h"
#include "hk_engine.h"

namespace {

/** The keys part's notes, with the beat each came on, and what is held. */
struct KeysRecorder final : hk::Band::Sink {
    struct Note {
        double beat;
        int32_t midi;
        float velocity;
    };
    std::vector<Note> notes;
    std::array<std::array<bool, 128>, hk::Band::kPlayers> down{};
    double beat = 0.0;
    int32_t offsWithoutOn = 0;

    void noteOn(int32_t player, int32_t midi, float velocity) noexcept override {
        if (player == hk::Band::kKeys) notes.push_back({beat, midi, velocity});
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
    /** A key at or above `from` held down on the keys part. */
    bool leadSounding(int32_t from) const {
        const auto& keys = down[static_cast<size_t>(hk::Band::kKeys)];
        return std::any_of(keys.begin() + from, keys.end(), [](bool d) { return d; });
    }
};

int32_t styleIndex(const char* name) {
    const auto styles = hk::bandStyles();
    for (size_t i = 0; i < styles.size(); ++i) {
        if (std::string(styles[i].name) == name) return static_cast<int32_t>(i);
    }
    return -1;
}

constexpr double kStep = 64.0 / 48000.0 * 2.0;  // beats per block at 120

/** Plays until the band ends itself (or `beats` run out), calling `each` after every block. */
template <typename Each>
void play(hk::Band& band, const hk::BandChart& chart, const hk::BandSettings& settings, double beats, KeysRecorder& out,
          Each each) {
    band.start(0.0);
    for (double beat = 0.0; beat < beats && band.playing(); beat += kStep) {
        out.beat = beat;
        band.tick(beat, 120.0f, &chart, settings, out);
        each(beat);
    }
}

/** The right hand's notes (or a line's) between two beats, as pitches. */
std::vector<int32_t> pitchesBetween(const KeysRecorder& out, double from, double to, int32_t lowest) {
    std::vector<int32_t> pitches;
    for (const KeysRecorder::Note& n : out.notes) {
        // Lateness and feel move a note by a few milliseconds either way.
        if (n.beat >= from - 0.1 && n.beat < to - 0.1 && n.midi >= lowest) pitches.push_back(n.midi);
    }
    return pitches;
}

}  // namespace

TEST_CASE("lead: the head comes first and last, note for note, with solos between and the tag from its end") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Cmaj7 | A7 | Dm7 | G7 | Em7 | A7 | Dm7 G7 | Cmaj7", 0, chart));
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    settings.lead = hk::LeadMode::TwoHands;
    settings.seed = 11;
    settings.choruses = 4;
    settings.ending = 1;
    hk::Band band;
    KeysRecorder out;
    play(band, chart, settings, 400.0, out, [](double) {});
    CHECK(!band.playing());
    CHECK(out.held() == 0);
    CHECK(out.offsWithoutOn == 0);

    const double chorus = 8.0 * 4.0;
    const std::vector<int32_t> headIn = pitchesBetween(out, 0.0, chorus, 60);
    const std::vector<int32_t> headOut = pitchesBetween(out, 3.0 * chorus, 4.0 * chorus, 60);
    const std::vector<int32_t> solo1 = pitchesBetween(out, chorus, 2.0 * chorus, 60);
    const std::vector<int32_t> solo2 = pitchesBetween(out, 2.0 * chorus, 3.0 * chorus, 60);
    std::printf("    head %zu notes, solos %zu and %zu\n", headIn.size(), solo1.size(), solo2.size());
    CHECK(headIn.size() >= 8);
    CHECK(headIn == headOut);
    CHECK(!solo1.empty() && !solo2.empty());
    CHECK(solo1 != headIn);
    CHECK(solo1 != solo2);

    // The tag plays the chart's last four bars twice: the head's last four bars, both times.
    const std::vector<int32_t> headEnd = pitchesBetween(out, 4.0 * 4.0, chorus, 60);
    const std::vector<int32_t> tag1 = pitchesBetween(out, 4.0 * chorus, 4.0 * chorus + 16.0, 60);
    const std::vector<int32_t> tag2 = pitchesBetween(out, 4.0 * chorus + 16.0, 4.0 * chorus + 32.0, 60);
    CHECK(tag1 == headEnd);
    CHECK(tag2 == headEnd);
}

TEST_CASE("lead: the same seed plays the same tune, another seed another, and a new key moves it") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Dm7 | G7 | Cmaj7 | Cmaj7 | Dm7 | G7 | Cmaj7 | A7", 0, chart));
    hk::BandSettings settings;
    settings.style = styleIndex("Bossa Nova");
    settings.lead = hk::LeadMode::Line;
    settings.choruses = 2;
    const auto head = [&](uint32_t seed, const hk::BandChart& c) {
        settings.seed = seed;
        hk::Band band;
        KeysRecorder out;
        play(band, c, settings, 32.0, out, [](double) {});
        band.stop(out);
        return pitchesBetween(out, 0.0, 32.0, 0);
    };
    const std::vector<int32_t> a = head(5, chart);
    CHECK(!a.empty());
    CHECK(a == head(5, chart));
    CHECK(a != head(6, chart));

    // Up a tone, the tune is the same tune, up a tone (or down by the octave the register needs).
    hk::BandChart up;
    CHECK(hk::parseChart("Dm7 | G7 | Cmaj7 | Cmaj7 | Dm7 | G7 | Cmaj7 | A7", 2, up));
    const std::vector<int32_t> b = head(5, up);
    CHECK(a.size() == b.size());
    bool moved = a.size() == b.size();
    for (size_t i = 0; moved && i < a.size(); ++i) moved = ((b[i] - a[i]) % 12 + 12) % 12 == 2;
    CHECK(moved);
}

TEST_CASE("lead: notes on a bar's first beat are tones of its chord") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Cmaj7 | Am7 | Dm7 | G7 | Fmaj7 | Bm7b5 E7 | Am7 | Am7", 0, chart));
    for (const char* style : {"Swing Comp", "Bossa Nova", "Slow Blues", "Pop Ballad", "Jazz Waltz"}) {
        for (uint32_t seed = 1; seed <= 4; ++seed) {
            hk::BandSettings settings;
            settings.style = styleIndex(style);
            settings.lead = hk::LeadMode::TwoHands;
            settings.seed = seed;
            settings.choruses = 3;
            const int32_t beats = hk::bandStyles()[static_cast<size_t>(settings.style)].beatsPerBar;
            hk::Band band;
            KeysRecorder out;
            play(band, chart, settings, 200.0, out, [](double) {});
            int32_t checked = 0, wrong = 0;
            for (const KeysRecorder::Note& n : out.notes) {
                if (n.midi < 60) continue;
                const double bars = n.beat / beats;
                const double nearest = std::round(bars);
                if (std::abs(bars - nearest) * beats > 0.05) continue;
                const auto bar = static_cast<int32_t>(nearest);
                if (bar >= 3 * chart.bars) continue;  // the last chord, after the choruses
                // The chord at the start of that bar, its notes, and a ninth where jazz takes one.
                hk::BandChord chord{};
                for (int32_t s = 0; s < chart.count; ++s) {
                    const hk::BandChart::Slot& slot = chart.slots[static_cast<size_t>(s)];
                    if (slot.bar < bar % chart.bars || (slot.bar == bar % chart.bars && slot.position < 1e-4f)) chord = slot.chord;
                }
                const uint32_t tones = hk::chordClasses(chord) | hk::rotateClasses(1u << 2, chord.root);
                ++checked;
                if (((tones >> (n.midi % 12)) & 1u) == 0) ++wrong;
            }
            CHECK(checked > 0);
            if (wrong > 0) std::printf("    %s seed %u: %d of %d downbeats off the chord\n", style, seed, wrong, checked);
            CHECK(wrong == 0);
        }
    }
}

TEST_CASE("lead: every style's lead stays in a pleasant register and level, and stops clean") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Dm7 G7 | Cmaj7 | Am7 D7 | Gm7 C7", 0, chart));
    const auto styles = hk::bandStyles();
    for (const hk::LeadMode mode : {hk::LeadMode::TwoHands, hk::LeadMode::Line}) {
        for (size_t i = 0; i < styles.size(); ++i) {
            hk::BandSettings settings;
            settings.style = static_cast<int32_t>(i);
            settings.lead = mode;
            settings.seed = static_cast<uint32_t>(i + 1);
            settings.busy = 1.0f;  // the busiest it gets
            hk::Band band;
            KeysRecorder out;
            play(band, chart, settings, 96.0, out, [](double) {});
            int32_t lead = 0, left = 0;
            for (const KeysRecorder::Note& n : out.notes) {
                CHECK(n.velocity > 0.0f && n.velocity <= 0.8f);
                if (mode == hk::LeadMode::Line) {
                    CHECK(n.midi >= 55 && n.midi <= 82);
                    ++lead;
                } else if (n.midi >= 60) {
                    CHECK(n.midi <= 84);
                    ++lead;
                } else {
                    CHECK(n.midi >= 46);
                    ++left;
                }
            }
            CHECK(lead > 8);
            // A pianist's left hand comps under the tune, unless the style has no piano part and no
            // chord changes to mark (it still marks those).
            if (mode == hk::LeadMode::TwoHands) CHECK(left > 0);
            band.stop(out);
            CHECK(out.held() == 0);
            CHECK(out.offsWithoutOn == 0);
        }
    }
}

TEST_CASE("lead: a solo breathes, and grows no busier than Busy allows") {
    hk::BandChart chart;
    CHECK(hk::parseChart("Dm7 | G7 | Cmaj7 | Cmaj7 | Em7 | A7 | Dm7 | G7", 0, chart));
    const auto measure = [&](float busy, double& silent, int32_t& notes) {
        hk::BandSettings settings;
        settings.style = styleIndex("Swing Comp");
        settings.lead = hk::LeadMode::Line;
        settings.seed = 3;
        settings.busy = busy;
        hk::Band band;
        KeysRecorder out;
        int32_t quiet = 0, samples = 0;
        // Choruses two to four of an endless band are solos.
        play(band, chart, settings, 4.0 * 32.0, out, [&](double beat) {
            if (beat < 32.0) return;
            ++samples;
            if (!out.leadSounding(0)) ++quiet;
        });
        silent = static_cast<double>(quiet) / std::max(samples, 1);
        notes = static_cast<int32_t>(pitchesBetween(out, 32.0, 128.0, 0).size());
    };
    double calmSilence = 0.0, busySilence = 0.0;
    int32_t calmNotes = 0, busyNotes = 0;
    measure(0.2f, calmSilence, calmNotes);
    measure(1.0f, busySilence, busyNotes);
    std::printf("    calm: %.0f%% rests, %d notes; busy: %.0f%% rests, %d notes\n", calmSilence * 100.0, calmNotes,
                busySilence * 100.0, busyNotes);
    CHECK(calmSilence > 0.25 && calmSilence < 0.85);
    CHECK(busySilence > 0.1);
    CHECK(busyNotes > calmNotes);
    // Never a wall of notes: at most about two notes a beat, even at its busiest.
    CHECK(busyNotes < 2 * 96);
}

TEST_CASE("lead: the engine passes the lead, the seed, the intro and the tag on to the band") {
    hk::Engine engine(48000.0, 256);
    CHECK(engine.setBandChart("C7 | F7 | C7 | C7 | F7 | F7 | G7 | C7", 0));
    hk::BandSettings settings;
    settings.style = styleIndex("Hot Club");  // no piano part: the keys are silent without a lead
    settings.intro = 1;
    settings.muted = 0b0111;                  // only the keys
    engine.setBandSettings(settings, 160.0f);
    engine.playBand();
    std::vector<float> l(256), r(256);
    double quiet = 0.0;
    for (int32_t i = 0; i < 200; ++i) {
        engine.render(l.data(), r.data(), 256);
        if (i == 20) CHECK(engine.bandBar() == 4);  // the intro starts four bars from the end
        for (const float x : l) quiet += static_cast<double>(x) * x;
    }
    engine.stopBand();
    for (int32_t i = 0; i < 400; ++i) engine.render(l.data(), r.data(), 256);

    settings.lead = hk::LeadMode::Line;
    settings.seed = 9;
    settings.intro = 0;
    engine.setBandSettings(settings, 160.0f);
    engine.playBand();
    double sung = 0.0;
    for (int32_t i = 0; i < 400; ++i) {
        engine.render(l.data(), r.data(), 256);
        for (const float x : l) sung += static_cast<double>(x) * x;
    }
    std::printf("    keys alone: %.2e without a lead, %.2e with one\n", quiet, sung);
    CHECK(quiet < 1e-6);
    CHECK(sung > 1e-3);
}

/**
 * @file TestComp.cpp
 * @brief Learning to comp: the voicings, where the hits fall, that what is shown is what plays, and
 *        that your keys are judged fairly.
 */
#include "TestFramework.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "band/Band.h"
#include "band/CompLesson.h"
#include "core/Engine.h"
#include "hk_engine.h"

namespace {

struct Recorder final : hk::Band::Sink {
    struct Note {
        int32_t player, midi;
        double beat;
    };
    std::vector<Note> notes;
    double beat = 0.0;
    void noteOn(int32_t player, int32_t midi, float) noexcept override { notes.push_back({player, midi, beat}); }
    void noteOff(int32_t, int32_t) noexcept override {}
};

int32_t styleIndex(const char* name) {
    const auto styles = hk::bandStyles();
    for (size_t i = 0; i < styles.size(); ++i) {
        if (std::string(styles[i].name) == name) return static_cast<int32_t>(i);
    }
    return -1;
}

/** A band with a lesson, played block by block at 120 bpm. */
struct Lesson {
    static constexpr double kStep = 64.0 / 48000.0 * 2.0;  // beats per block at 120
    hk::Band band;
    hk::BandChart chart;
    const hk::BandChart* playing = &chart;
    hk::BandSettings settings;
    Recorder out;
    double beat = 0.0;

    Lesson(const char* text, hk::CompVoicing voicing, hk::CompRhythm rhythm, const char* style = "Swing Comp") {
        CHECK(hk::parseChart(text, 0, chart));
        settings.style = styleIndex(style);
        settings.compVoicing = voicing;
        settings.compRhythm = rhythm;
        settings.swing = 0.5f;
        band.start(0.0);
    }
    void tick() {
        out.beat = beat;
        band.tick(beat, 120.0f, playing, settings, out);
        beat += kStep;
    }
    std::vector<hk::CompHit> hits(double ahead = 64.0) const {
        std::array<hk::CompHit, 48> buffer{};
        hk::CompState state;
        const int32_t count = band.compHits(beat, ahead, buffer.data(), 48, state);
        return {buffer.begin(), buffer.begin() + count};
    }
};

int32_t classes(const hk::CompVoice& voice) {
    int32_t mask = 0;
    for (int32_t i = 0; i < voice.count; ++i) mask |= 1 << (voice.notes[static_cast<size_t>(i)] % 12);
    return mask;
}

hk::BandChord chord(const char* symbol) {
    hk::BandChord c;
    CHECK(hk::parseChord(symbol, 0, c));
    return c;
}

}  // namespace

// ---- Voicings ------------------------------------------------------------------------------------

TEST_CASE("comp: guide tones walk a ii-V-I a semitone at a time") {
    hk::CompVoice voice;
    voice = hk::voiceComp(chord("Dm7"), hk::CompVoicing::GuideTones, voice);
    CHECK(voice.count == 2 && voice.notes[0] == 53 && voice.notes[1] == 60);  // F3 C4
    voice = hk::voiceComp(chord("G7"), hk::CompVoicing::GuideTones, voice);
    CHECK(voice.notes[0] == 53 && voice.notes[1] == 59);  // F3 B3: the C falls to B
    voice = hk::voiceComp(chord("Cmaj7"), hk::CompVoicing::GuideTones, voice);
    CHECK(voice.notes[0] == 52 && voice.notes[1] == 59);  // E3 B3: the F falls to E

    // Rootless: the A and B forms take turns, and no voice leaps.
    hk::CompVoice rootless;
    rootless = hk::voiceComp(chord("Dm7"), hk::CompVoicing::Rootless, rootless);
    for (const char* next : {"G7", "Cmaj7", "A7", "Dm7"}) {
        const hk::CompVoice moved = hk::voiceComp(chord(next), hk::CompVoicing::Rootless, rootless);
        CHECK(moved.count == 4);
        for (size_t i = 0; i < 4; ++i) CHECK(std::abs(moved.notes[i] - rootless.notes[i]) <= 4);
        rootless = moved;
    }
}

TEST_CASE("comp: every voicing is its chord, in a left hand's reach") {
    using hk::ChordKind;
    for (int32_t kind = 0; kind < static_cast<int32_t>(ChordKind::Count); ++kind) {
        for (int32_t root = 0; root < 12; ++root) {
            const hk::BandChord c{root, root, static_cast<ChordKind>(kind)};
            const hk::ChordTones tones = hk::chordTones(c.kind);
            const int32_t third = 1 << ((root + tones.third) % 12);
            const int32_t seventh = 1 << ((root + tones.seventh) % 12);
            for (int32_t v = 1; v < static_cast<int32_t>(hk::CompVoicing::Count); ++v) {
                const auto voicing = static_cast<hk::CompVoicing>(v);
                const hk::CompVoice voice = hk::voiceComp(c, voicing, {});
                CHECK(voice.count >= 2);
                if (voice.count < 2) continue;
                CHECK(voice.notes[0] >= 41 && voice.notes[static_cast<size_t>(voice.count - 1)] <= 79);
                // One hand: a shell's tenth (root, seventh, third above) is the widest.
                CHECK(voice.notes[static_cast<size_t>(voice.count - 1)] - voice.notes[0] <= (voicing == hk::CompVoicing::Shells ? 16 : 14));
                for (int32_t i = 1; i < voice.count; ++i) CHECK(voice.notes[static_cast<size_t>(i)] > voice.notes[static_cast<size_t>(i - 1)]);
                // The third says major or minor, and anything but a triad has its seventh.
                CHECK((classes(voice) & third) != 0);
                if (voicing != hk::CompVoicing::Triads) CHECK((classes(voice) & seventh) != 0);
            }
        }
    }
}

TEST_CASE("comp: a long progression neither climbs nor sinks") {
    // Round the cycle of fifths four times: 48 chords, every key.
    hk::CompVoice voice;
    int32_t lowest = 127, highest = 0;
    double moved = 0.0;
    for (int32_t i = 0; i < 48; ++i) {
        const hk::BandChord c{(i * 5) % 12, (i * 5) % 12, i % 2 == 0 ? hk::ChordKind::Min7 : hk::ChordKind::Dom7};
        const hk::CompVoice next = hk::voiceComp(c, hk::CompVoicing::Rootless, voice);
        if (voice.count == 4) {
            for (size_t n = 0; n < 4; ++n) moved += std::abs(next.notes[n] - voice.notes[n]);
        }
        voice = next;
        lowest = std::min<int32_t>(lowest, voice.notes[0]);
        highest = std::max<int32_t>(highest, voice.notes[3]);
    }
    CHECK(lowest >= 48 && highest <= 76);
    CHECK(moved / 47.0 <= 8.0);  // two semitones a finger at most, on average
}

// ---- Rhythm --------------------------------------------------------------------------------------

namespace {

std::vector<double> hitTimes(hk::CompRhythm rhythm, std::vector<bool>* pushed = nullptr) {
    Lesson lesson("C | F G | C | C", hk::CompVoicing::GuideTones, rhythm);
    lesson.tick();
    std::vector<double> times;
    for (const hk::CompHit& hit : lesson.hits()) {
        if (hit.at >= 8.0) break;
        times.push_back(hit.at);
        if (pushed != nullptr) pushed->push_back(hit.pushed);
    }
    return times;
}

bool same(const std::vector<double>& a, std::initializer_list<double> b) {
    if (a.size() != b.size()) return false;
    size_t i = 0;
    for (const double t : b) {
        if (std::abs(a[i++] - t) > 1e-6) return false;
    }
    return true;
}

}  // namespace

TEST_CASE("comp: each rhythm puts its hits where a pianist would") {
    // On the change: each bar and each new chord.
    CHECK(same(hitTimes(hk::CompRhythm::OnTheChange), {0.0, 4.0, 6.0}));
    // Charleston: one and the and of two; G, which it would miss, gets one where it begins.
    CHECK(same(hitTimes(hk::CompRhythm::Charleston), {0.0, 1.5, 4.0, 5.5, 6.0}));
    // Two and four, which already catch every chord here.
    CHECK(same(hitTimes(hk::CompRhythm::TwoAndFour), {1.0, 3.0, 5.0, 7.0}));
    // Anticipate: the first chord on the beat, then each new one half a beat early.
    std::vector<bool> pushed;
    CHECK(same(hitTimes(hk::CompRhythm::Anticipate, &pushed), {0.0, 3.5, 5.5, 7.5}));
    CHECK(pushed.size() == 4 && !pushed[0] && pushed[1] && pushed[2] && pushed[3]);
}

TEST_CASE("comp: a push plays the chord it reaches for, and the swing moves the off-beats") {
    Lesson lesson("C | F", hk::CompVoicing::GuideTones, hk::CompRhythm::Anticipate);
    lesson.settings.swing = 0.64f;
    lesson.tick();
    const auto hits = lesson.hits();
    CHECK(hits.size() >= 2);
    CHECK(std::abs(hits[1].at - 3.64) < 1e-6);
    CHECK(hits[1].chord.root == 5 && std::string(hits[1].name.data()) == "F");
    CHECK(std::abs(hits[1].chordAt - 4.0) < 1e-6);
    CHECK(hits[0].fresh && hits[1].fresh);
}

// ---- Show Me -------------------------------------------------------------------------------------

TEST_CASE("comp: in Show Me the pianist plays exactly what was shown, a bar ahead") {
    Lesson lesson("Dm7 | G7 | Cmaj7 A7 | Dm7 G7", hk::CompVoicing::Rootless, hk::CompRhythm::Charleston);
    std::map<int64_t, hk::CompHit> shown;  // by when it is due, in thousandths of a beat
    std::map<int64_t, double> firstSeen;
    while (lesson.beat < 40.0) {
        lesson.tick();
        for (const hk::CompHit& hit : lesson.hits()) {
            const auto key = static_cast<int64_t>(std::lround(hit.at * 1000.0));
            if (!firstSeen.count(key)) firstSeen[key] = lesson.beat;
            shown[key] = hit;
        }
    }
    int32_t checked = 0;
    for (const auto& [key, hit] : shown) {
        if (hit.at > 36.0) break;
        // Seen at least a bar before it was due (the first bar excepted: nothing comes before it).
        if (hit.at >= 4.0) CHECK(hit.at - firstSeen[key] >= 4.0 - 0.01);
        // Played: each of its notes, on the piano, at its time.
        for (int32_t n = 0; n < hit.voice.count; ++n) {
            const int32_t midi = hit.voice.notes[static_cast<size_t>(n)];
            const bool played = std::any_of(lesson.out.notes.begin(), lesson.out.notes.end(), [&](const Recorder::Note& note) {
                return note.player == hk::Band::kKeys && note.midi == midi && std::abs(note.beat - hit.at) < 4.0 * Lesson::kStep;
            });
            CHECK(played);
        }
        CHECK(hit.grade == hk::CompGrade::Passed || hit.grade == hk::CompGrade::Coming);
        ++checked;
    }
    CHECK(checked >= 20);
    // And nothing else: every piano note belongs to a hit.
    for (const Recorder::Note& note : lesson.out.notes) {
        if (note.player != hk::Band::kKeys || note.beat > 36.0) continue;
        const bool planned = std::any_of(shown.begin(), shown.end(), [&](const auto& entry) {
            return std::abs(entry.second.at - note.beat) < 4.0 * Lesson::kStep && entry.second.voice.contains(note.midi);
        });
        CHECK(planned);
    }
}

TEST_CASE("comp: a change of lesson or chart is planned again, and off leaves the style's own pianist") {
    Lesson lesson("Dm7 | G7 | Cmaj7 | Cmaj7", hk::CompVoicing::GuideTones, hk::CompRhythm::OnTheChange);
    while (lesson.beat < 2.0) lesson.tick();
    CHECK(lesson.hits().size() >= 3);
    for (const hk::CompHit& hit : lesson.hits()) CHECK(hit.voice.count == 2);
    lesson.settings.compVoicing = hk::CompVoicing::Rootless;
    lesson.tick();
    for (const hk::CompHit& hit : lesson.hits()) {
        if (!hit.sent) CHECK(hit.voice.count == 4);
    }
    hk::BandChart other;
    CHECK(hk::parseChart("Ebm7 | Ab7 | Dbmaj7 | Dbmaj7", 0, other));
    lesson.playing = &other;  // a new chart, as Keys moving round each chorus sends
    lesson.tick();
    for (const hk::CompHit& hit : lesson.hits()) {
        if (!hit.sent) CHECK(hit.chord.root == 3 || hit.chord.root == 8 || hit.chord.root == 1);
    }
    lesson.settings.compVoicing = hk::CompVoicing::Off;
    lesson.tick();
    CHECK(lesson.hits().empty());
}

TEST_CASE("comp: a loop set from a bar before it keeps the lesson's times round in step with the band's") {
    Lesson lesson("Dm7 | G7 | Cmaj7 | A7", hk::CompVoicing::GuideTones, hk::CompRhythm::OnTheChange);
    while (lesson.beat < 1.0) lesson.tick();
    // From the first bar, a loop of the last two: the band goes to it at the bar line and counts
    // that as a time round, and so must the hits planned across it.
    lesson.settings.loopFirst = 2;
    lesson.settings.loopLast = 3;
    int32_t checked = 0, wrong = 0;
    while (lesson.beat < 30.0) {
        lesson.tick();
        // Early in a bar: the band counts its next time round as soon as the last bar's steps are
        // worked out, to give the app time to change key for it.
        const double into = std::fmod(lesson.beat, 4.0);
        if (lesson.beat < 4.0 || into < 0.5 || into > 2.5) continue;
        const double barStart = lesson.beat - into;
        for (const hk::CompHit& hit : lesson.hits()) {
            if (hit.at < barStart - 1e-6 || hit.at >= barStart + 4.0 - 1e-6) continue;
            wrong += hit.pass != lesson.band.pass() ? 1 : 0;
            ++checked;
        }
    }
    CHECK(checked > 100);
    CHECK(wrong == 0);
    CHECK(lesson.band.pass() >= 3);
}

TEST_CASE("comp: a change made as a bar ends keeps the hits left in it") {
    // The G comes on the last sixteenth, after the last eighth the band's players count. By then the
    // band has worked the bar out and looks to the next, and a lesson planned again from there must
    // not forget the hit still to come in this one.
    Lesson lesson("Dm7 | C . . . . . . . . . . . . . . G", hk::CompVoicing::GuideTones, hk::CompRhythm::OnTheChange);
    while (lesson.beat < 7.45) lesson.tick();
    const auto before = lesson.hits();
    const bool shown = std::any_of(before.begin(), before.end(), [](const hk::CompHit& hit) { return std::abs(hit.at - 7.75) < 1e-6; });
    CHECK(shown);
    lesson.settings.compRhythm = hk::CompRhythm::Charleston;
    while (lesson.beat < 9.0) lesson.tick();
    const bool played = std::any_of(lesson.out.notes.begin(), lesson.out.notes.end(), [](const Recorder::Note& note) {
        return note.player == hk::Band::kKeys && std::abs(note.beat - 7.75) < 4.0 * Lesson::kStep;
    });
    CHECK(played);
    // And the bars after it are in the new rhythm: one, and the and of two.
    const auto after = lesson.hits();
    const bool charleston = std::any_of(after.begin(), after.end(), [](const hk::CompHit& hit) { return std::abs(hit.at - 9.5) < 1e-6; });
    CHECK(charleston);
}

// ---- Your Turn -----------------------------------------------------------------------------------

TEST_CASE("comp: your turn is judged on the notes and the time") {
    Lesson lesson("Dm7 | G7 | Cmaj7 | Cmaj7", hk::CompVoicing::GuideTones, hk::CompRhythm::OnTheChange);
    lesson.settings.muted = 1u << hk::Band::kKeys;
    // What to do on each hit, in order: exact; an octave up; one note; nothing; exact but 100 ms
    // late; exact 50 ms early; a wrong note and a missing one.
    std::map<int64_t, int32_t> order;
    std::vector<int32_t> down;
    const auto release = [&](double at) {
        for (const int32_t midi : down) lesson.band.hearComp(midi, false, at);
        down.clear();
    };
    const auto strike = [&](const std::vector<int32_t>& keys, double at) {
        release(at);
        for (const int32_t midi : keys) {
            lesson.band.hearComp(midi, true, at);
            down.push_back(midi);
        }
    };
    std::map<int32_t, bool> done;
    // Up to just before the next hit would be missed.
    while (lesson.beat < 27.0) {
        lesson.tick();
        const double now = lesson.beat - Lesson::kStep;  // the tick just played
        for (const hk::CompHit& hit : lesson.hits()) {
            const auto key = static_cast<int64_t>(std::lround(hit.at * 1000.0));
            if (!order.count(key)) order[key] = static_cast<int32_t>(order.size());
            const int32_t index = order[key];
            if (done[index]) continue;
            std::vector<int32_t> notes(hit.voice.notes.begin(), hit.voice.notes.begin() + hit.voice.count);
            const double lead = index == 4 ? 0.2 : index == 5 ? -0.1 : 0.0;  // 0.1 s is 0.2 beats at 120
            if (now < hit.at + lead) continue;
            done[index] = true;
            switch (index) {
                case 0: strike(notes, now); break;
                case 1: strike({notes[0] + 12, notes[1] + 12}, now); break;
                case 2: strike({notes[0]}, now); break;
                case 3: release(now); break;
                case 4: case 5: strike(notes, now); break;
                case 6: strike({notes[0], notes[0] + 1}, now); break;
                default: break;
            }
        }
    }
    std::array<hk::CompHit, 48> all{};
    hk::CompState state;
    lesson.band.compHits(lesson.beat, 64.0, all.data(), 48, state);

    // Nothing from the pianist: it is your turn.
    for (const Recorder::Note& note : lesson.out.notes) CHECK(note.player != hk::Band::kKeys);
    // The first time round: exact, an octave up, one note of two, nothing.
    CHECK(state.lastScore.judged == 4);
    CHECK(state.lastScore.right == 2);
    CHECK(state.lastScore.onTime == 3);
    // The second: late but right, early but right, wrong.
    CHECK(state.score.judged == 3);
    CHECK(state.score.right == 2);
    CHECK(state.score.onTime == 2);
}

TEST_CASE("comp: a note the chords share may be held over, as it should be") {
    Lesson lesson("Dm7 | G7", hk::CompVoicing::GuideTones, hk::CompRhythm::OnTheChange);
    lesson.settings.muted = 1u << hk::Band::kKeys;
    lesson.tick();
    // Dm7 is F3 C4; G7 is F3 B3. Keep the F down and move only the C.
    lesson.band.hearComp(53, true, 0.0);
    lesson.band.hearComp(60, true, 0.0);
    while (lesson.beat < 4.0) lesson.tick();
    lesson.band.hearComp(60, false, 4.0);
    lesson.band.hearComp(59, true, 4.0);
    while (lesson.beat < 6.0) lesson.tick();
    const auto hits = lesson.hits();
    CHECK(hits.size() >= 2);
    CHECK(hits[0].grade == hk::CompGrade::Right);
    CHECK(hits[1].grade == hk::CompGrade::Right);
    CHECK(std::abs(hits[1].timingMs) < 5.0f);
}

TEST_CASE("comp: the lesson reaches the app through the engine") {
    hk::Engine engine(48000.0, 256);
    CHECK(engine.setBandChart("Dm7 | G7 | Cmaj7 | Cmaj7", 0));
    hk::BandSettings settings;
    settings.style = styleIndex("Swing Comp");
    settings.compVoicing = hk::CompVoicing::ThreeNote;
    settings.compRhythm = hk::CompRhythm::Charleston;
    engine.setBandSettings(settings, 120.0f);
    engine.playBand();
    std::vector<float> l(256), r(256);
    for (int32_t i = 0; i < 40; ++i) engine.render(l.data(), r.data(), 256);
    std::array<hk::CompHit, 48> hits{};
    hk::CompState state;
    const int32_t count = engine.compForecast(hits.data(), 48, state);
    CHECK(count >= 4);
    CHECK(state.beatsPerBar == 4 && state.tempo == 120.0f && state.position > 0.0);
    for (int32_t i = 0; i < count; ++i) {
        CHECK(hits[static_cast<size_t>(i)].voice.count == 3);
        CHECK(std::strlen(hits[static_cast<size_t>(i)].name.data()) > 0);
    }
    engine.stopBand();
}

TEST_CASE("comp: the chords looked at before Play are the ones the lesson plays") {
    const char* text = "Dm7 G7 | Cmaj7 | Am7 D7 | Gmaj7 | Cm7 F7 | Bbmaj7 | Em7b5 A7 | Dm7";
    for (const hk::CompVoicing voicing : {hk::CompVoicing::GuideTones, hk::CompVoicing::Rootless, hk::CompVoicing::Shells}) {
        for (const hk::CompRhythm rhythm : {hk::CompRhythm::OnTheChange, hk::CompRhythm::Anticipate}) {
            Lesson lesson(text, voicing, rhythm);
            std::array<hk::CompVoice, hk::BandChart::kMaxSlots> preview{};
            hk::voiceChart(lesson.chart, voicing, 0, preview);
            std::map<int64_t, hk::CompHit> shown;
            while (lesson.beat < 33.0) {
                lesson.tick();
                for (const hk::CompHit& hit : lesson.hits()) shown[std::lround(hit.at * 1000.0)] = hit;
            }
            int32_t checked = 0;
            for (const auto& [key, hit] : shown) {
                if (hit.chordAt >= 32.0 - 1e-6) continue;  // the first time round only
                int32_t slot = -1;
                for (int32_t s = 0; s < lesson.chart.count; ++s) {
                    const hk::BandChart::Slot& here = lesson.chart.slots[static_cast<size_t>(s)];
                    if (std::abs(here.bar * 4.0 + here.position * 4.0 - hit.chordAt) < 1e-6) slot = s;
                }
                CHECK(slot >= 0);
                if (slot < 0) continue;
                const hk::CompVoice& voice = preview[static_cast<size_t>(slot)];
                CHECK(voice.count == hit.voice.count);
                for (int32_t n = 0; n < voice.count; ++n) CHECK(voice.notes[static_cast<size_t>(n)] == hit.voice.notes[static_cast<size_t>(n)]);
                ++checked;
            }
            CHECK(checked >= 12);
        }
    }
}

TEST_CASE("comp: the chart's chords reach the app, voiced, through the API") {
    hk_engine* engine = hk_engine_create(48000.0, 256);
    CHECK(hk_engine_band_set_chart(engine, "Dm7 G7 | Cmaj7 | . | A7", 2));
    std::array<hk_chart_chord, 8> chords{};
    const int32_t count = hk_engine_band_get_chart_chords(engine, HK_COMP_GUIDE_TONES, 0, chords.data(), 8);
    CHECK(count == 4);
    CHECK(std::string(chords[0].name) == "Em7" && chords[0].root == 4 && chords[0].bar == 0);
    CHECK(std::string(chords[1].name) == "A7" && std::abs(chords[1].position - 0.5f) < 1e-6f);
    CHECK(chords[3].bar == 3);
    // E minor seven: E G B D. Its guide tones are G and D.
    CHECK(chords[0].chord_notes == ((1u << 4) | (1u << 7) | (1u << 11) | (1u << 2)));
    CHECK(chords[0].count == 2);
    for (int32_t n = 0; n < chords[0].count; ++n) {
        const int32_t pc = chords[0].notes[n] % 12;
        CHECK(pc == 7 || pc == 2);
    }
    CHECK(hk_engine_band_get_chart_chords(engine, HK_COMP_OFF, 0, chords.data(), 8) == 4 && chords[2].count == 0);
    hk_engine_destroy(engine);
}

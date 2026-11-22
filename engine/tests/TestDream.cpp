/**
 * @file TestDream.cpp
 * @brief The dream player: its moods, its notes, its timer, and how it plays through the engine.
 */
#include "TestFramework.h"

#include <algorithm>
#include <numeric>
#include <set>
#include <string>
#include <vector>

#include "band/Dream.h"
#include "fx/Binaural.h"
#include "core/Engine.h"
#include "core/Presets.h"
#include "model/Temperament.h"

namespace {

struct Recorder final : hk::Dream::Sink {
    struct Note {
        int32_t voice, midi;
        double at;
    };
    std::vector<Note> notes;
    std::array<std::array<bool, 128>, hk::Dream::kVoices> down{};
    double now = 0.0;
    int32_t offsWithoutOn = 0;

    void noteOn(int32_t voice, int32_t midi, float) noexcept override {
        notes.push_back({voice, midi, now});
        down[static_cast<size_t>(voice)][static_cast<size_t>(midi)] = true;
    }
    void noteOff(int32_t voice, int32_t midi) noexcept override {
        if (!down[static_cast<size_t>(voice)][static_cast<size_t>(midi)]) ++offsWithoutOn;
        down[static_cast<size_t>(voice)][static_cast<size_t>(midi)] = false;
    }
    int32_t held() const {
        int32_t count = 0;
        for (const auto& voice : down) count += static_cast<int32_t>(std::count(voice.begin(), voice.end(), true));
        return count;
    }
};

constexpr double kBlock = 256.0 / 48000.0;

/** Plays `seconds` of a dream, a block at a time. */
void run(hk::Dream& dream, const hk::DreamSettings& settings, double seconds, Recorder& out) {
    const double end = out.now + seconds;
    for (; out.now < end; out.now += kBlock) dream.tick(out.now, settings, out);
}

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

TEST_CASE("dream: every mood's sounds exist, it can rest on its chords, and its loops never line up") {
    for (int32_t index = 0; index < static_cast<int32_t>(hk::dreamMoods().size()); ++index) {
        const hk::DreamMood& mood = hk::dreamMoods()[static_cast<size_t>(index)];
        int32_t voices = 0;
        for (const hk::DreamVoice& voice : mood.voices) {
            if (voice.role == hk::DreamRole::None) continue;
            ++voices;
            for (const char* sound : voice.sounds) CHECK(sound != nullptr && hk::findPreset(sound) >= 0);
        }
        CHECK(voices >= 3);
        // Home has a perfect fifth, and so do at least two other chords, in either mode.
        for (const auto& mode : mood.modes) {
            int32_t chords = 0;
            for (int32_t d = 0; d < 7; ++d) {
                chords += (mode[static_cast<size_t>((d + 4) % 7)] - mode[static_cast<size_t>(d)] + 12) % 12 == 7 ? 1 : 0;
            }
            CHECK((mode[4] - mode[0]) == 7);
            CHECK(chords >= 3);
        }
        // Every piece's loops stay out of step for an hour, to a tenth of a second.
        for (uint32_t seed = 1; seed <= 200; ++seed) {
            const hk::DreamPlan plan = hk::dreamPlan(index, seed);
            for (size_t a = 0; a < plan.loopSeconds.size(); ++a) {
                for (size_t b = a + 1; b < plan.loopSeconds.size(); ++b) {
                    const auto ta = static_cast<int64_t>(std::lround(plan.loopSeconds[a] * 10.0f));
                    const auto tb = static_cast<int64_t>(std::lround(plan.loopSeconds[b] * 10.0f));
                    CHECK(std::lcm(ta, tb) > 36000);
                }
            }
        }
    }
}

TEST_CASE("dream: pieces of one mood differ in their sounds, surroundings, mode and loops") {
    for (int32_t index = 0; index < static_cast<int32_t>(hk::dreamMoods().size()); ++index) {
        std::set<std::string> sounds;
        std::set<int32_t> scenes, modes;
        std::set<int32_t> loops;
        for (uint32_t seed = 1; seed <= 60; ++seed) {
            const hk::DreamPlan plan = hk::dreamPlan(index, seed);
            std::string line;
            for (int32_t voice = 0; voice < hk::Dream::kVoices; ++voice) {
                const char* sound = hk::dreamSound(index, plan, voice);
                line += sound != nullptr ? sound : "-";
            }
            sounds.insert(line);
            scenes.insert(plan.scene);
            modes.insert(plan.mode);
            loops.insert(static_cast<int32_t>(plan.loopSeconds[0] * 10.0f));
        }
        CHECK(sounds.size() >= 10);
        CHECK(scenes.size() >= 2);
        CHECK(modes.size() == 2);
        CHECK(loops.size() >= 20);
        CHECK(hk::dreamPlan(index, 5).loopSeconds == hk::dreamPlan(index, 5).loopSeconds);
    }
}

TEST_CASE("dream: every note is in the key of its moment, notes keep coming, and a stop lets go of all") {
    struct Checked final : hk::Dream::Sink {
        Recorder inner;
        const hk::Dream* dream = nullptr;
        int32_t outside = 0;
        void noteOn(int32_t voice, int32_t midi, float velocity) noexcept override {
            // Drums have no key.
            const bool drums = dream->moodInfo().voices[static_cast<size_t>(voice)].role == hk::DreamRole::Rhythm;
            outside += !drums && (dream->scale() >> (midi % 12) & 1u) == 0 ? 1 : 0;
            inner.noteOn(voice, midi, velocity);
        }
        void noteOff(int32_t voice, int32_t midi) noexcept override { inner.noteOff(voice, midi); }
    };
    for (int32_t mood = 0; mood < static_cast<int32_t>(hk::dreamMoods().size()); ++mood) {
        for (const float density : {0.0f, 0.5f, 1.0f}) {
            hk::Dream dream;
            Checked out;
            out.dream = &dream;
            hk::DreamSettings settings;
            settings.key = 2;
            settings.density = density;
            dream.start(0.0, mood, 7 + static_cast<uint32_t>(mood), settings);
            std::set<int32_t> homes;
            for (double t = 0.0; t < 40.0 * 60.0; t += kBlock) {
                out.inner.now = t;
                dream.tick(t, settings, out);
                homes.insert(dream.home());
            }
            CHECK(dream.playing());
            CHECK(out.outside == 0);
            // Something sounds in every minute: it never falls silent for good.
            for (double minute = 0.0; minute < 40.0; minute += 1.0) {
                const bool any = std::any_of(out.inner.notes.begin(), out.inner.notes.end(), [&](const auto& n) {
                    return n.at >= minute * 60.0 && n.at < (minute + 1.0) * 60.0;
                });
                CHECK(any);
            }
            CHECK(out.inner.offsWithoutOn == 0);
            CHECK(homes.count(2) == 1);
            dream.stop(out);
            CHECK(out.inner.held() == 0);
            CHECK(!dream.playing());
        }
    }
}

TEST_CASE("dream: over an hour the sections move the energy, rest the phrases, and the key wanders home") {
    int32_t rested = 0, wandered = 0;
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        hk::Dream dream;
        Recorder out;
        dream.start(0.0, 0, seed, {});
        float low = 1.0f, high = 0.0f;
        bool rests = false, away = false;
        for (double t = 0.0; t < 60.0 * 60.0; t += 1.0) {
            run(dream, {}, 1.0, out);
            if (t < 120.0) continue;
            low = std::min(low, dream.energy());
            high = std::max(high, dream.energy());
            rests = rests || dream.resting();
            away = away || dream.home() != 0;
        }
        CHECK(high - low > 0.3f);
        rested += rests ? 1 : 0;
        wandered += away ? 1 : 0;
        CHECK(dream.home() == 0 || dream.home() == 5 || dream.home() == 7);
    }
    CHECK(rested >= 2);
    CHECK(wandered >= 2);
}

TEST_CASE("dream: the same seed plays the same piece, and another seed another") {
    const auto piece = [](uint32_t seed) {
        hk::Dream dream;
        Recorder out;
        dream.start(0.0, 0, seed, {});
        run(dream, {}, 300.0, out);
        std::vector<int32_t> midi;
        for (const auto& note : out.notes) midi.push_back(note.midi * 1000 + static_cast<int32_t>(note.at * 10.0));
        return midi;
    };
    CHECK(piece(42) == piece(42));
    CHECK(piece(42) != piece(43));
}

TEST_CASE("dream: a piece is the same whatever was played before it") {
    // The first round of every loop is written at the start. It used to be written with the
    // settings of the piece before, so a seed did not give one piece.
    hk::DreamSettings busy;
    busy.density = 1.0f;
    busy.key = 4;
    const auto notes = [&](hk::Dream& dream) {
        Recorder out;
        dream.start(0.0, 0, 7, busy);
        CHECK(dream.home() == 4);  // in its key from the start, not from the first chord
        run(dream, busy, 90.0, out);
        std::vector<int32_t> midi;
        for (const auto& note : out.notes) midi.push_back(note.midi * 1000 + static_cast<int32_t>(note.at * 10.0));
        dream.stop(out);
        return midi;
    };
    hk::Dream fresh;
    const std::vector<int32_t> first = notes(fresh);

    hk::Dream used;
    hk::DreamSettings sparse;
    sparse.density = 0.0f;
    sparse.key = 9;
    Recorder before;
    used.start(0.0, 1, 3, sparse);
    run(used, sparse, 5.0, before);
    used.stop(before);
    CHECK(first.size() > 10);
    CHECK(notes(used) == first);
}

TEST_CASE("dream: the chords move, and come home") {
    hk::Dream dream;
    Recorder out;
    dream.start(0.0, 0, 3, {});
    std::set<int32_t> roots;
    int32_t homes = 0, previous = -1;
    for (double t = 0.0; t < 30.0 * 60.0; t += 5.0) {
        run(dream, {}, 5.0, out);
        uint32_t notes = 0;
        int32_t root = -1;
        CHECK(dream.chord(notes, root));
        roots.insert(root);
        if (root == dream.home() && previous != root) ++homes;
        previous = root;
    }
    CHECK(roots.size() >= 3);
    CHECK(homes >= 5);
}

TEST_CASE("dream: a timer fades out and stops inside its time, and a new key waits for a chord") {
    hk::Dream dream;
    Recorder out;
    hk::DreamSettings settings;
    settings.minutes = 3.0f;
    dream.start(0.0, 1, 5, settings);
    run(dream, settings, 60.0, out);
    CHECK(dream.playing() && !dream.ending());
    CHECK(dream.level() == 1.0f);
    run(dream, settings, 60.0 + 30.0, out);  // 2:30, a minute into the fade
    CHECK(dream.ending());
    CHECK(dream.level() > 0.0f && dream.level() < 0.5f);
    run(dream, settings, 30.0, out);
    CHECK(!dream.playing());
    CHECK(out.held() == 0);

    hk::Dream keyed;
    Recorder heard;
    hk::DreamSettings key;
    keyed.start(0.0, 0, 9, key);
    run(keyed, key, 10.0, heard);
    const uint32_t inC = keyed.scale();
    key.key = 1;
    run(keyed, key, 1.0, heard);
    CHECK(keyed.scale() == inC);  // still in C until the chord changes
    run(keyed, key, 120.0, heard);
    CHECK(keyed.scale() == ((inC << 1) | (inC >> 11)) % 4096u);
}

TEST_CASE("dream: it plays through the engine, gives way to the band, and leaves the patch alone") {
    hk::Engine engine(48000.0, 256);
    const float room = engine.params().get(hk::ParamId::ReverbMix);
    hk::DreamSettings settings;
    settings.density = 1.0f;
    engine.setDreamSettings(0, settings, 11);
    engine.playDream();
    engine.rebuildNow();
    CHECK(energy(engine, 8 * 188) > 1e-3);  // eight seconds
    CHECK(engine.dreamPlaying());
    CHECK(engine.partSettings(HK_PART_BAND_GUITAR).enabled);
    CHECK(engine.params().get(hk::ParamId::ReverbMix) == room);

    engine.endDream(1.0f);
    energy(engine, 2 * 188);
    CHECK(!engine.dreamPlaying());
    CHECK(!engine.partSettings(HK_PART_BAND_GUITAR).enabled);

    engine.playDream();
    energy(engine, 188);
    CHECK(engine.dreamPlaying());
    engine.playBand();
    energy(engine, 8);
    CHECK(!engine.dreamPlaying());
    CHECK(engine.bandPlaying());
    engine.stopBand();
    energy(engine, 8);
}

TEST_CASE("dream: a binaural beat puts one tone in each ear, the beat apart") {
    hk::BinauralBeat beat;
    beat.prepare(48000.0);
    std::vector<float> l(48000 * 10, 0.0f), r(48000 * 10, 0.0f);
    for (size_t at = 0; at < l.size(); at += 256) {
        beat.process(l.data() + at, r.data() + at, 256, 200.0f, 10.0f, 0.1f);
    }
    // Rising zero crossings over the last two seconds, once the glides have settled.
    const auto hz = [](const std::vector<float>& x) {
        int32_t crossings = 0;
        for (size_t n = x.size() - 96000; n < x.size(); ++n) crossings += x[n - 1] < 0.0f && x[n] >= 0.0f ? 1 : 0;
        return crossings / 2.0;
    };
    CHECK_NEAR(hz(l), 200.0, 1.0);
    CHECK_NEAR(hz(r), 210.0, 1.0);
    float peak = 0.0f;
    for (size_t n = l.size() - 48000; n < l.size(); ++n) peak = std::max(peak, std::abs(l[n]));
    CHECK_NEAR(peak, 0.1f, 0.005f);
}

TEST_CASE("dream: its tuning is its own parts', and the band's sounds bring concert pitch back") {
    hk::Engine engine(48000.0, 256);
    hk::DreamSettings settings;
    engine.setDreamSettings(0, settings, 3, 432.0f, 6.0f);
    engine.playDream();
    engine.rebuildNow();
    energy(engine, 4);
    CHECK(engine.partParam(HK_PART_BAND_GUITAR, hk::ParamId::TuningA4) == 432.0f);
    CHECK(engine.params().get(hk::ParamId::TuningA4) == 440.0f);  // the keyboard's own sound
    engine.setDreamSettings(0, settings, 3, 438.0f, 6.0f);
    CHECK(engine.partParam(HK_PART_BAND_GUITAR, hk::ParamId::TuningA4) == 438.0f);
    engine.playBand();
    energy(engine, 4);
    CHECK(engine.partParam(HK_PART_BAND_GUITAR, hk::ParamId::TuningA4) == 440.0f);
    engine.stopBand();
}

TEST_CASE("dream: what it forecasts for sure is what it plays, and the next chord is the one that comes") {
    for (int32_t mood = 0; mood < static_cast<int32_t>(hk::dreamMoods().size()); ++mood) {
        hk::Dream dream;
        Recorder out;
        hk::DreamSettings settings;
        settings.density = 0.8f;
        dream.start(0.0, mood, 21, settings);
        int32_t promised = 0, kept = 0, chords = 0, chordsKept = 0;
        for (int32_t look = 0; look < 40; ++look) {
            run(dream, settings, 7.3, out);
            std::array<hk::DreamEvent, 128> events{};
            const int32_t count = dream.forecast(events.data(), 128, 10.0);
            const double now = dream.elapsed();
            std::vector<hk::DreamEvent> sure;
            int32_t nextRoot = -1;
            double nextAt = 0.0;
            for (int32_t i = 0; i < count; ++i) {
                const hk::DreamEvent& e = events[static_cast<size_t>(i)];
                if (e.kind == hk::DreamEvent::Phrase && e.certainty >= 1.0f && e.at > now + 0.2 && e.at < now + 6.0) sure.push_back(e);
                if (e.kind == hk::DreamEvent::Chord && e.at > now) {
                    nextRoot = e.midi;
                    nextAt = e.at;
                }
            }
            const size_t before = out.notes.size();
            run(dream, settings, 6.5, out);
            for (const hk::DreamEvent& e : sure) {
                ++promised;
                const bool played = std::any_of(out.notes.begin() + static_cast<std::ptrdiff_t>(before), out.notes.end(),
                                                [&](const Recorder::Note& n) {
                                                    return n.midi == e.midi && std::abs(n.at - e.at) < 0.06;
                                                });
                kept += played ? 1 : 0;
            }
            if (nextRoot >= 0 && nextAt < dream.elapsed() - 0.2) {
                ++chords;
                uint32_t notes = 0;
                int32_t root = -1;
                dream.chord(notes, root);
                chordsKept += root == nextRoot ? 1 : 0;
            }
        }
        const bool phrases = std::any_of(hk::dreamMoods()[static_cast<size_t>(mood)].voices.begin(),
                                         hk::dreamMoods()[static_cast<size_t>(mood)].voices.end(),
                                         [](const hk::DreamVoice& v) { return v.role == hk::DreamRole::Phrases; });
        CHECK(!phrases || promised > 10);
        CHECK(kept == promised);
        CHECK(chordsKept >= chords - 1);  // a key wandering at a section can still overrule one
    }
}

TEST_CASE("dream: the drums' strokes are forecast as strokes, never as phrase notes, and after them") {
    int32_t moodsWithDrums = 0;
    for (int32_t mood = 0; mood < static_cast<int32_t>(hk::dreamMoods().size()); ++mood) {
        const auto& voices = hk::dreamMoods()[static_cast<size_t>(mood)].voices;
        const bool drums = std::any_of(voices.begin(), voices.end(), [](const hk::DreamVoice& v) { return v.role == hk::DreamRole::Rhythm; });
        hk::Dream dream;
        Recorder out;
        hk::DreamSettings settings;
        settings.density = 0.8f;
        dream.start(0.0, mood, 5, settings);
        int32_t strokes = 0;
        for (int32_t look = 0; look < 12; ++look) {
            run(dream, settings, 3.1, out);
            std::array<hk::DreamEvent, 128> events{};
            const int32_t count = dream.forecast(events.data(), 128, 24.0);
            bool seenStroke = false;
            for (int32_t i = 0; i < count; ++i) {
                const hk::DreamEvent& e = events[static_cast<size_t>(i)];
                const hk::DreamRole role = voices[e.voice].role;
                if (e.kind == hk::DreamEvent::Stroke) {
                    seenStroke = true;
                    ++strokes;
                    CHECK(role == hk::DreamRole::Rhythm);
                } else {
                    CHECK(!seenStroke);  // last, so they never crowd out the rest
                }
                if (e.kind == hk::DreamEvent::Phrase) CHECK(role == hk::DreamRole::Phrases);
                if (e.kind == hk::DreamEvent::Glint) CHECK(role == hk::DreamRole::Glints);
            }
        }
        if (drums) {
            ++moodsWithDrums;
            CHECK(strokes > 0);
        } else {
            CHECK(strokes == 0);
        }
    }
    CHECK(moodsWithDrums > 0);
}

namespace {

int32_t phraseVoice(int32_t mood) {
    const auto& voices = hk::dreamMoods()[static_cast<size_t>(mood)].voices;
    for (int32_t v = 0; v < hk::Dream::kVoices; ++v) {
        if (voices[static_cast<size_t>(v)].role == hk::DreamRole::Phrases) return v;
    }
    return -1;
}

int32_t chordRoot(const hk::Dream& dream) {
    uint32_t notes = 0;
    int32_t root = -1;
    dream.chord(notes, root);
    return root;
}

/** How many times the chord changes in `seconds`. */
int32_t chordChanges(hk::Dream& dream, const hk::DreamSettings& settings, double seconds, Recorder& out) {
    int32_t changes = 0, root = chordRoot(dream);
    for (double t = 0.0; t < seconds; t += 0.5) {
        run(dream, settings, 0.5, out);
        if (chordRoot(dream) != root) ++changes;
        root = chordRoot(dream);
    }
    return changes;
}

}  // namespace

TEST_CASE("dream: right notes play the nearest note of the scale, a chord tone first") {
    const uint32_t cMajor = 0b101010110101;  // C D E F G A B
    const uint32_t cChord = (1u << 0) | (1u << 4) | (1u << 7);
    const uint32_t dChord = (1u << 2) | (1u << 5) | (1u << 9);
    CHECK(hk::dreamRightNote(60, cMajor, cChord) == 60);
    CHECK(hk::dreamRightNote(61, cMajor, cChord) == 60);  // C is in the chord, D is not
    CHECK(hk::dreamRightNote(61, cMajor, dChord) == 62);
    CHECK(hk::dreamRightNote(66, cMajor, 0) == 67);       // neither: the one above
    CHECK(hk::dreamRightNote(70, 0, 0) == 70);            // no dream, no change
}

TEST_CASE("dream: playing along, it makes room and waits for you, and comes back when you stop") {
    const int32_t mood = 0;
    const int32_t voice = phraseVoice(mood);
    hk::DreamSettings settings;
    settings.density = 0.8f;
    settings.listen = hk::kDreamMakeRoom | hk::kDreamWaitForMe;

    // The same piece left alone, for its chords.
    hk::Dream alone;
    Recorder aloneOut;
    alone.start(0.0, mood, 5, settings);
    run(alone, settings, 20.0, aloneOut);
    const int32_t aloneChanges = chordChanges(alone, settings, 120.0, aloneOut);

    hk::Dream dream;
    Recorder out;
    dream.start(0.0, mood, 5, settings);
    run(dream, settings, 20.0, out);
    CHECK(dream.room(voice) == 1.0f);
    dream.hear(64, 0.6f, true, out.now);  // held for two minutes
    run(dream, settings, 1.0, out);
    CHECK(dream.room(voice) < 0.5f);
    CHECK(dream.hearing());
    const int32_t heldChanges = chordChanges(dream, settings, 119.0, out);
    CHECK(heldChanges < aloneChanges);
    CHECK(heldChanges >= 1);  // it waits, but not for ever
    dream.hear(64, 0.0f, false, out.now);
    run(dream, settings, 8.0, out);
    CHECK(!dream.hearing());
    CHECK(dream.room(voice) > 0.95f);

    // Off, it does neither.
    settings.listen = 0;
    dream.hear(64, 0.6f, true, out.now);
    run(dream, settings, 1.0, out);
    CHECK(dream.room(voice) > 0.99f);
}

TEST_CASE("dream: a chord of the key you hold becomes its chord") {
    hk::DreamSettings settings;
    settings.listen = hk::kDreamFollowChords;
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        hk::Dream dream;
        Recorder out;
        dream.start(0.0, 0, seed, settings);  // Sleep in C: Ionian or Lydian, both with A minor and E minor
        run(dream, settings, 12.0, out);
        // A minor, unless that is the chord already: then E minor.
        const bool onA = chordRoot(dream) == 9;
        const std::array<int32_t, 3> keys = onA ? std::array<int32_t, 3>{52, 55, 59} : std::array<int32_t, 3>{57, 60, 64};
        for (int32_t k : keys) dream.hear(k, 0.5f, true, out.now);
        run(dream, settings, 0.5, out);
        CHECK(chordRoot(dream) == (onA ? 4 : 9));
        // A cluster that is no chord of the key changes nothing.
        for (int32_t k : keys) dream.hear(k, 0.0f, false, out.now);
        const int32_t before = chordRoot(dream);
        for (int32_t k : {61, 62, 63}) dream.hear(k, 0.5f, true, out.now);
        run(dream, settings, 0.5, out);
        CHECK(chordRoot(dream) == before);
    }
}

TEST_CASE("dream: a phrase you play comes back in a loop, shown ahead as yours, and played as shown") {
    const int32_t mood = 0;
    const int32_t voice = phraseVoice(mood);
    hk::DreamSettings settings;
    settings.density = 0.8f;
    settings.listen = hk::kDreamEchoMe;
    hk::Dream dream;
    Recorder out;
    dream.start(0.0, mood, 9, settings);
    run(dream, settings, 15.0, out);
    for (int32_t k : {64, 67, 69}) {
        dream.hear(k, 0.7f, true, out.now);
        run(dream, settings, 0.4, out);
        dream.hear(k, 0.0f, false, out.now);
        run(dream, settings, 0.2, out);
    }
    run(dream, settings, 3.0, out);  // the silence that ends it

    std::array<hk::DreamEvent, 128> events{};
    const int32_t count = dream.forecast(events.data(), 128, 60.0);
    std::vector<hk::DreamEvent> yours;
    for (int32_t i = 0; i < count; ++i) {
        const hk::DreamEvent& e = events[static_cast<size_t>(i)];
        if (e.yours && e.at > dream.elapsed() + 0.2) yours.push_back(e);
    }
    // Its first time round is sure, unless a chord change before it moves a note off the pad.
    std::sort(yours.begin(), yours.end(), [](const auto& a, const auto& b) { return a.at < b.at; });
    CHECK(yours.size() >= 3);
    yours.resize(std::min<size_t>(yours.size(), 3));
    for (const hk::DreamEvent& e : yours) CHECK(e.certainty >= 0.75f);
    CHECK(yours.front().at < dream.elapsed() + 30.0);  // back within a loop
    const size_t before = out.notes.size();
    run(dream, settings, 60.0, out);
    for (const hk::DreamEvent& e : yours) {
        CHECK(e.voice == voice);
        const bool played = std::any_of(out.notes.begin() + static_cast<std::ptrdiff_t>(before), out.notes.end(), [&](const Recorder::Note& n) {
            return std::abs(n.midi - e.midi) <= (e.certainty >= 1.0f ? 0 : 1) && std::abs(n.at - e.at) < 0.06;
        });
        CHECK(played);
    }
    // In the key, as everything it plays: the phrase was E, G and A, a semitone at most off the pad.
    for (const hk::DreamEvent& e : yours) {
        const int32_t pc = e.midi % 12;
        CHECK(pc == 4 || pc == 7 || pc == 9 || pc == 5 || pc == 6 || pc == 8 || pc == 10 || pc == 3);
    }

    // Off, a phrase is not echoed.
    settings.listen = 0;
    hk::Dream quiet;
    Recorder quietOut;
    quiet.start(0.0, mood, 9, settings);
    run(quiet, settings, 15.0, quietOut);
    for (int32_t k : {64, 67}) {
        quiet.hear(k, 0.7f, true, quietOut.now);
        run(quiet, settings, 0.3, quietOut);
        quiet.hear(k, 0.0f, false, quietOut.now);
    }
    run(quiet, settings, 3.0, quietOut);
    const int32_t later = quiet.forecast(events.data(), 128, 60.0);
    int32_t echoed = 0;
    for (int32_t i = 0; i < later; ++i) echoed += events[static_cast<size_t>(i)].yours && events[static_cast<size_t>(i)].at > quiet.elapsed() ? 1 : 0;
    CHECK(echoed == 0);
}

TEST_CASE("dream: a sustain pedal let go stops the keyboard's notes while a dream plays") {
    // Two engines play the same dream; one also plays a note under the pedal. Once the pedal is up
    // the difference between them, which is the note, must die away as it does with no dream.
    const auto run = [](bool dream, bool note, std::vector<float>& out) {
        hk::Engine engine(48000.0, 256);
        hk::DreamSettings settings;
        settings.listen = 0;
        if (dream) {
            engine.setDreamSettings(0, settings, 11);
            engine.playDream();
        }
        engine.rebuildNow();
        std::vector<float> l(256), r(256);
        const auto blocks = [&](int32_t count) {
            for (int32_t i = 0; i < count; ++i) {
                engine.render(l.data(), r.data(), 256);
                out.insert(out.end(), l.begin(), l.end());
            }
        };
        blocks(188);  // a second, so the dream is under way
        engine.setPedal(hk::Pedal::Sustain, 1.0f);
        if (note) engine.noteOn(60, 0.8f);
        blocks(94);
        if (note) engine.noteOff(60);
        blocks(94);
        engine.setPedal(hk::Pedal::Sustain, 0.0f);
        blocks(3 * 188);
    };
    const auto tail = [](const std::vector<float>& a, const std::vector<float>& b, size_t from, size_t to) {
        double total = 0.0;
        for (size_t n = from; n < to; ++n) total += (a[n] - (b.empty() ? 0.0f : b[n])) * (a[n] - (b.empty() ? 0.0f : b[n]));
        return total;
    };
    std::vector<float> withNote, without, alone, silence;
    run(true, true, withNote);
    run(true, false, without);
    run(false, true, alone);
    const size_t held = static_cast<size_t>(188 + 94) * 256, up = static_cast<size_t>(188 + 188) * 256;
    const size_t late = up + 2 * 48000;
    const double dreamHeld = tail(withNote, without, held, up), dreamLate = tail(withNote, without, late, late + 48000);
    const double aloneHeld = tail(alone, silence, held, up), aloneLate = tail(alone, silence, late, late + 48000);
    // The keyboard keeps its own room: the note dies away as it does with no dream, not in the
    // mood's long hall (which left it ringing for seconds, as if the pedal had stuck).
    CHECK(dreamLate / dreamHeld < 1e-6);
    CHECK_NEAR(dreamLate / dreamHeld, aloneLate / aloneHeld, 1e-7);
}

namespace {

int32_t moodNamed(const char* name) {
    const auto moods = hk::dreamMoods();
    for (size_t i = 0; i < moods.size(); ++i) {
        if (std::string(moods[i].name) == name) return static_cast<int32_t>(i);
    }
    return -1;
}

}  // namespace

TEST_CASE("dream: world tunings sit where their traditions put them") {
    CHECK_NEAR(hk::temperamentStepCents(hk::kTemperamentRast, 4), 350.0, 1e-9);   // Rast's half-flat third
    CHECK_NEAR(hk::temperamentStepCents(hk::kTemperamentRast, 11), 1050.0, 1e-9);
    CHECK_NEAR(hk::temperamentStepCents(hk::kTemperamentBayati, 2), 150.0, 1e-9);
    CHECK_NEAR(hk::temperamentStepCents(hk::kTemperamentRaga, 1), 90.2, 0.1);    // komal re, low
    CHECK_NEAR(hk::temperamentStepCents(hk::kTemperamentRaga, 4), 386.3, 0.1);   // a just Ga
    // Slendro's five steps are nearly equal: about 240 cents each.
    const std::array<int32_t, 5> slendro = {0, 2, 5, 7, 9};
    for (size_t i = 1; i < slendro.size(); ++i) {
        const double step = hk::temperamentStepCents(hk::kTemperamentSlendro, slendro[i]) -
                            hk::temperamentStepCents(hk::kTemperamentSlendro, slendro[i - 1]);
        CHECK_NEAR(step, 240.0, 1e-9);
    }
}

TEST_CASE("dream: drone music stays on home, never wanders, and keeps to its raga's notes") {
    for (const char* name : {"Yaman", "Malkauns", "Rast", "Slendro"}) {
        const int32_t mood = moodNamed(name);
        CHECK(mood >= 0);
        const hk::DreamMood& m = hk::dreamMoods()[static_cast<size_t>(mood)];
        CHECK(m.still);
        hk::Dream dream;
        Recorder out;
        hk::DreamSettings settings;
        settings.key = 1;
        settings.density = 0.9f;
        dream.start(0.0, mood, 11, settings);
        std::set<int32_t> roots, homes, phrasePitchClasses;
        for (double t = 0.0; t < 50.0 * 60.0; t += 10.0) {
            const size_t before = out.notes.size();
            run(dream, settings, 10.0, out);
            uint32_t notes = 0;
            int32_t root = -1;
            if (dream.chord(notes, root)) roots.insert(root);
            homes.insert(dream.home());
            for (size_t i = before; i < out.notes.size(); ++i) {
                if (m.voices[static_cast<size_t>(out.notes[i].voice)].role == hk::DreamRole::Phrases) {
                    phrasePitchClasses.insert(((out.notes[i].midi - 1) % 12 + 12) % 12);
                }
            }
        }
        CHECK(roots.size() == 1);
        CHECK(homes.size() == 1);
        // The phrases use only the steps the scale keeps (a five-note raga's two others never sound).
        uint32_t allowed = 0;
        const auto& mode = m.modes[0];
        for (size_t i = 0; i < mode.size(); ++i) {
            if ((m.skip[0] >> i & 1u) == 0) allowed |= 1u << mode[i];
            if (m.down[0][i] != 0) allowed |= 1u << ((mode[i] + m.down[0][i] + 12) % 12);
        }
        for (const int32_t pc : phrasePitchClasses) CHECK((allowed >> pc & 1u) != 0);
        CHECK(phrasePitchClasses.size() >= 4);
    }
}

TEST_CASE("dream: Rast's seventh is half-flat going up and a full flat coming down") {
    const int32_t mood = moodNamed("Rast");
    hk::Dream dream;
    Recorder out;
    hk::DreamSettings settings;
    settings.density = 1.0f;
    int32_t sevenths = 0, flats = 0;
    for (uint32_t seed = 1; seed <= 6; ++seed) {
        dream.start(0.0, mood, seed, settings);
        out.notes.clear();
        out.now = 0.0;
        run(dream, settings, 20.0 * 60.0, out);
        for (const auto& n : out.notes) {
            if (hk::dreamMoods()[static_cast<size_t>(mood)].voices[static_cast<size_t>(n.voice)].role != hk::DreamRole::Phrases) continue;
            sevenths += n.midi % 12 == 11 ? 1 : 0;
            flats += n.midi % 12 == 10 ? 1 : 0;
        }
        dream.stop(out);
    }
    CHECK(sevenths > 0);
    CHECK(flats > 0);
}

TEST_CASE("dream: a world mood tunes its parts on home, and follows a new key") {
    hk::Engine engine(48000.0, 256);
    hk::DreamSettings settings;
    settings.key = 2;
    const int32_t mood = moodNamed("Rast");
    engine.setDreamSettings(mood, settings, 3, 440.0f, 0.0f);
    engine.playDream();
    engine.rebuildNow();
    energy(engine, 4);
    CHECK(engine.partParam(HK_PART_BAND_GUITAR, hk::ParamId::Temperament) == static_cast<float>(hk::kTemperamentRast));
    CHECK(engine.partParam(HK_PART_BAND_GUITAR, hk::ParamId::TemperamentKey) == 2.0f);
    CHECK(engine.params().get(hk::ParamId::Temperament) == 0.0f);  // the keyboard's own sound
    settings.key = 7;
    engine.setDreamSettings(mood, settings, 3, 440.0f, 0.0f);
    CHECK(engine.partParam(HK_PART_BAND_GUITAR, hk::ParamId::TemperamentKey) == 7.0f);
    // A mood of the first fourteen leaves the parts' temperament as their sounds set it.
    engine.setDreamSettings(0, settings, 3, 440.0f, 0.0f);
    engine.playDream();
    engine.rebuildNow();
    energy(engine, 4);
    CHECK(engine.partParam(HK_PART_BAND_GUITAR, hk::ParamId::Temperament) == 0.0f);
    engine.stopDream();
}

TEST_CASE("dream: a chosen scale arrives with a chord, and its notes are the ones played") {
    struct Checked final : hk::Dream::Sink {
        const hk::Dream* dream = nullptr;
        int32_t notes = 0, outside = 0;
        void noteOn(int32_t, int32_t midi, float) noexcept override {
            ++notes;
            outside += (dream->scale() >> (midi % 12) & 1u) == 0 ? 1 : 0;
        }
        void noteOff(int32_t, int32_t) noexcept override {}
    };
    int32_t blues = -1;
    for (size_t i = 0; i < hk::dreamScales().size(); ++i) {
        if (std::string(hk::dreamScales()[i].name) == "Blues") blues = static_cast<int32_t>(i);
    }
    CHECK(blues > 0);
    hk::Dream dream;
    Checked out;
    out.dream = &dream;
    hk::DreamSettings settings;
    settings.density = 1.0f;
    dream.start(0.0, 0, 5, settings);
    double t = 0.0;
    for (; t < 60.0; t += kBlock) dream.tick(t, settings, out);
    settings.scale = blues;
    for (; t < 180.0; t += kBlock) dream.tick(t, settings, out);  // a chord or more later
    out.notes = out.outside = 0;
    for (; t < 480.0; t += kBlock) dream.tick(t, settings, out);
    // Blues on home: home, E flat, F, G flat, G and B flat (from C), and nothing else.
    const uint32_t onC = (1u << 0) | (1u << 3) | (1u << 5) | (1u << 6) | (1u << 7) | (1u << 10);
    const int32_t home = dream.home();
    CHECK(dream.scale() == (((onC << home) | (onC >> (12 - home))) & 0xFFFu));
    CHECK(out.notes > 20);
    CHECK(out.outside == 0);
}

TEST_CASE("dream: a mood's drums keep its cycle, softly filled out when it is fuller") {
    const int32_t mood = moodNamed("Keherwa Morning");
    const hk::DreamMood& m = hk::dreamMoods()[static_cast<size_t>(mood)];
    int32_t drums = -1;
    for (int32_t v = 0; v < hk::Dream::kVoices; ++v) {
        if (m.voices[static_cast<size_t>(v)].role == hk::DreamRole::Rhythm) drums = v;
    }
    CHECK(drums >= 0);
    const auto strokes = [&](float density) {
        hk::Dream dream;
        Recorder out;
        hk::DreamSettings settings;
        settings.density = density;
        dream.start(0.0, mood, 9, settings);
        run(dream, settings, 120.0, out);
        std::vector<double> at;
        for (const auto& n : out.notes) {
            if (n.voice == drums && n.midi != 36) at.push_back(n.at);
        }
        return at;
    };
    const std::vector<double> full = strokes(1.0f);
    // Keherwa at 76 beats a minute, one stroke a beat, after the drone has come in.
    CHECK(!full.empty());
    CHECK(full.front() >= 7.9);
    const double beat = 60.0 / 76.0;
    for (size_t i = 1; i < full.size(); ++i) {
        const double steps = (full[i] - full[i - 1]) / beat;
        CHECK(std::abs(steps - std::round(steps)) < 0.05);
    }
    CHECK(strokes(0.0f).size() < full.size());
}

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
            outside += (dream->scale() >> (midi % 12) & 1u) == 0 ? 1 : 0;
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
            dream.start(0.0, mood, 7 + static_cast<uint32_t>(mood));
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
        dream.start(0.0, 0, seed);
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
        dream.start(0.0, 0, seed);
        run(dream, {}, 300.0, out);
        std::vector<int32_t> midi;
        for (const auto& note : out.notes) midi.push_back(note.midi * 1000 + static_cast<int32_t>(note.at * 10.0));
        return midi;
    };
    CHECK(piece(42) == piece(42));
    CHECK(piece(42) != piece(43));
}

TEST_CASE("dream: the chords move, and come home") {
    hk::Dream dream;
    Recorder out;
    dream.start(0.0, 0, 3);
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
    dream.start(0.0, 1, 5);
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
    keyed.start(0.0, 0, 9);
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
        dream.start(0.0, mood, 21);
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

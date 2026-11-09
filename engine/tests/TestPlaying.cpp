/**
 * @file TestPlaying.cpp
 * @brief The playing tools: chord roots, arpeggiator, strum, Chord Follow, tempo and looper.
 */
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "TestFramework.h"
#include "core/ChordRoot.h"
#include "core/Engine.h"
#include "instruments/guitar/GuitarInstrument.h"
#include "core/Looper.h"
#include "core/MidiFile.h"
#include "core/Performer.h"
#include "core/Presets.h"
#include "hk_engine.h"

namespace {

using hk::Performer;

/** Remembers what a performer sends. */
struct Recorder final : hk::PerformerSink {
    std::vector<std::pair<int, int>> events;  // key, +1 on or -1 off
    void noteOn(int32_t key, float) noexcept override { events.emplace_back(key, 1); }
    void noteOff(int32_t key) noexcept override { events.emplace_back(key, -1); }
    std::vector<int> ons() const {
        std::vector<int> keys;
        for (const auto& [key, kind] : events) {
            if (kind > 0) keys.push_back(key);
        }
        return keys;
    }
    int down() const {
        int count = 0;
        for (const auto& [key, kind] : events) count += kind;
        return count;
    }
};

uint32_t classes(std::initializer_list<int> notes) {
    uint32_t mask = 0;
    for (const int n : notes) mask |= 1u << (n % 12);
    return mask;
}

/** Runs `beats` of a performer at 120 bpm in blocks of 64 frames. */
void run(Performer& performer, Recorder& out, double& beat, double beats) {
    const double step = 2.0 * 64.0 / 48000.0;
    const double end = beat + beats;
    while (beat < end) {
        beat += step;
        performer.tick(beat, beat * 0.5, out);
    }
}

Performer arpeggiator(Recorder& out, Performer::Mode mode, int stepsPerBeat = 4, int octaves = 1) {
    Performer performer;
    Performer::Settings s;
    s.arpeggiate = true;
    s.mode = mode;
    s.stepsPerBeat = stepsPerBeat;
    s.octaves = octaves;
    performer.configure(s, out);
    return performer;
}

}  // namespace

TEST_CASE("chord root: shapes, inversions and the bass") {
    CHECK(hk::chordRoot(classes({0, 4, 7}), 0) == 0);        // C
    CHECK(hk::chordRoot(classes({4, 7, 12}), 4) == 0);       // C/E
    CHECK(hk::chordRoot(classes({7, 12, 16}), 7) == 0);      // C/G
    CHECK(hk::chordRoot(classes({9, 12, 16}), 9) == 9);      // Am
    CHECK(hk::chordRoot(classes({2, 5, 9}), 2) == 2);        // Dm
    CHECK(hk::chordRoot(classes({7, 11, 14, 17}), 7) == 7);  // G7
    CHECK(hk::chordRoot(classes({11, 14, 17, 19}), 11) == 7);// G7/B
    CHECK(hk::chordRoot(classes({0, 5, 7}), 0) == 0);        // Csus4
    CHECK(hk::chordRoot(classes({9, 12, 16, 19}), 9) == 9);  // Am7, not C6: the bass decides
    CHECK(hk::chordRoot(classes({0, 4, 7, 9}), 0) == 0 || hk::chordRoot(classes({0, 4, 7, 9}), 0) == 9);
    CHECK(hk::chordRoot(classes({5}), 5) == 5);              // a single note is its own root
    CHECK(hk::chordRoot(0, 0) == -1);
}

TEST_CASE("arpeggiator: orders") {
    const std::vector<std::pair<Performer::Mode, std::vector<int>>> cases = {
        {Performer::Mode::Up, {40, 44, 47, 40, 44, 47}},
        {Performer::Mode::Down, {47, 44, 40, 47, 44, 40}},
        {Performer::Mode::UpDown, {40, 44, 47, 44, 40, 44, 47}},
    };
    for (const auto& [mode, expected] : cases) {
        Recorder out;
        Performer p = arpeggiator(out, mode);
        double beat = 1.0;
        p.tick(beat, 0.0, out);
        p.keyOn(40, 0.7f, out);
        p.keyOn(47, 0.7f, out);
        p.keyOn(44, 0.7f, out);
        run(p, out, beat, 4.0);
        const std::vector<int> played = out.ons();
        // A pattern starts when its first key lands, before the others have been pressed, so
        // look for the cycle once it has settled.
        const auto found = std::search(played.begin(), played.end(), expected.begin(), expected.end());
        CHECK(found != played.end());
    }
}

TEST_CASE("arpeggiator: a settled pattern plays in order, up the octaves") {
    Recorder out;
    Performer p = arpeggiator(out, Performer::Mode::Up, 4, 2);
    double beat = 1.0;
    p.tick(beat, 0.0, out);
    p.keyOn(40, 0.7f, out);
    p.keyOn(44, 0.7f, out);
    run(p, out, beat, 2.0);
    const std::vector<int> played = out.ons();
    CHECK(played.size() >= 8);
    const std::vector<int> expected = {44, 52, 56, 40};  // after the first note, which played alone
    // The cycle of four repeats whichever point it is read from.
    bool found = false;
    for (size_t i = 0; i + 4 <= played.size(); ++i) {
        found = found || std::equal(expected.begin(), expected.end(), played.begin() + static_cast<long>(i));
    }
    CHECK(found);
}

TEST_CASE("arpeggiator: the first note sounds at once and stays on the grid") {
    Recorder out;
    Performer p = arpeggiator(out, Performer::Mode::Up, 2);
    double beat = 3.2;
    p.tick(beat, 0.0, out);
    p.keyOn(40, 0.7f, out);
    CHECK(out.ons().size() == 1);  // no wait for the grid
    // Steps land on half beats: 3.5 is the next line.
    run(p, out, beat, 0.2);
    CHECK(out.ons().size() == 1);
    run(p, out, beat, 0.15);
    CHECK(out.ons().size() == 2);
}

TEST_CASE("arpeggiator: releasing the keys ends it, and hold keeps it going") {
    Recorder out;
    Performer p = arpeggiator(out, Performer::Mode::Up);
    double beat = 1.0;
    p.keyOn(40, 0.7f, out);
    run(p, out, beat, 0.5);
    p.keyOff(40, out);
    CHECK(out.down() == 0);
    const size_t count = out.ons().size();
    run(p, out, beat, 1.0);
    CHECK(out.ons().size() == count);

    Recorder held;
    Performer q;
    Performer::Settings s;
    s.arpeggiate = true;
    s.hold = true;
    s.stepsPerBeat = 4;
    q.configure(s, held);
    q.keyOn(40, 0.7f, held);
    q.keyOff(40, held);
    run(q, held, beat, 1.0);
    CHECK(held.ons().size() >= 3);
    // The next chord replaces it.
    q.keyOn(50, 0.7f, held);
    q.keyOff(50, held);
    run(q, held, beat, 1.0);
    CHECK(held.ons().back() == 50);
}

TEST_CASE("arpeggiator: a chord held high folds back instead of falling silent") {
    // C7, E7, G7 climbing four octaves: three of its twelve steps fit below the top key. The rest
    // used to be skipped, leaving most of every round silent.
    Recorder out;
    Performer p = arpeggiator(out, Performer::Mode::Up, 4, 4);
    double beat = 1.0;
    p.tick(beat, 0.0, out);
    p.keyOn(75, 0.7f, out);
    p.keyOn(79, 0.7f, out);
    p.keyOn(82, 0.7f, out);
    run(p, out, beat, 6.0);
    const std::vector<int> played = out.ons();
    CHECK(played.size() >= 23);  // a note on every one of the 24 steps, give or take the edge
    for (const int key : played) {
        CHECK(key < hk::kNumKeys);
        CHECK(key >= 75);  // folded into the top octaves, never below what was held
        const int pitch = key % 12;
        CHECK(pitch == 75 % 12 || pitch == 79 % 12 || pitch == 82 % 12);
    }
}

TEST_CASE("arpeggiator: turning it off leaves nothing sounding") {
    Recorder out;
    Performer p = arpeggiator(out, Performer::Mode::Up);
    double beat = 1.0;
    p.keyOn(40, 0.7f, out);
    p.configure(Performer::Settings{}, out);
    CHECK(out.down() == 0);
    CHECK(p.idle());
}

TEST_CASE("arpeggiator: a slower rate keeps it going") {
    // The grid is counted in steps of the rate. Going from eight a beat to one, the old count was
    // eight times too far ahead, and the arpeggio waited for a clock that would never get there.
    Recorder out;
    Performer p;
    Performer::Settings s;
    s.arpeggiate = true;
    s.stepsPerBeat = 8;
    p.configure(s, out);
    double beat = 1000.0;  // the shared clock has been running a while
    p.tick(beat, 0.0, out);
    p.keyOn(40, 0.7f, out);
    p.keyOn(44, 0.7f, out);
    run(p, out, beat, 4.0);
    const size_t before = out.ons().size();
    CHECK(before >= 30);
    s.stepsPerBeat = 1;
    p.configure(s, out);
    run(p, out, beat, 8.0);
    const size_t slow = out.ons().size() - before;
    CHECK(slow >= 7);
    CHECK(slow <= 9);
    // And faster again, without a burst to catch up.
    s.stepsPerBeat = 4;
    p.configure(s, out);
    const size_t middle = out.ons().size();
    run(p, out, beat, 2.0);
    CHECK(out.ons().size() - middle >= 7);
    CHECK(out.ons().size() - middle <= 9);
}

TEST_CASE("arpeggiator: hold switched off lets go of the keys already up") {
    Performer::Settings s;
    s.arpeggiate = true;
    s.stepsPerBeat = 4;
    s.hold = true;

    // Every key up: the arpeggio ends with the hold.
    Recorder out;
    Performer p;
    p.configure(s, out);
    double beat = 10.0;
    p.tick(beat, 0.0, out);
    p.keyOn(40, 0.7f, out);
    p.keyOff(40, out);
    run(p, out, beat, 2.0);
    CHECK(out.ons().size() >= 7);
    Performer::Settings off = s;
    off.hold = false;
    p.configure(off, out);
    CHECK(out.down() == 0);
    const size_t count = out.ons().size();
    run(p, out, beat, 4.0);
    CHECK(out.ons().size() == count);
    CHECK(!p.tracks(40));

    // One key still down: it carries on alone, and ends when that key does.
    Recorder some;
    Performer q;
    q.configure(s, some);
    q.tick(beat, 0.0, some);
    q.keyOn(40, 0.7f, some);
    q.keyOn(47, 0.7f, some);
    q.keyOff(40, some);
    run(q, some, beat, 2.0);
    q.configure(off, some);
    const size_t from = some.ons().size();
    run(q, some, beat, 2.0);
    const std::vector<int> played = some.ons();
    CHECK(played.size() >= from + 7);
    for (size_t i = from; i < played.size(); ++i) CHECK(played[i] == 47);
    q.keyOff(47, some);
    CHECK(some.down() == 0);
    const size_t ended = some.ons().size();
    run(q, some, beat, 2.0);
    CHECK(some.ons().size() == ended);
}

TEST_CASE("chord follow: switched on or off under an arpeggio, nothing runs on") {
    Performer::Settings arp;
    arp.arpeggiate = true;
    arp.stepsPerBeat = 4;
    Performer::Settings both = arp;
    both.follow = Performer::Follow::RootFifth;

    // Off: the bass notes it fed the arpeggiator go with it.
    {
        Recorder out;
        Performer p;
        p.configure(both, out);
        double beat = 10.0;
        p.tick(beat, 0.0, out);
        p.keyOn(39, 0.7f, out);
        p.keyOn(43, 0.7f, out);
        run(p, out, beat, 2.0);
        CHECK(out.ons().size() >= 7);
        p.configure(arp, out);
        CHECK(out.down() == 0);
        // The keys are not the arpeggiator's, so their release goes past it.
        CHECK(!p.tracks(39));
        CHECK(!p.tracks(43));
        const size_t count = out.ons().size();
        run(p, out, beat, 4.0);
        CHECK(out.ons().size() == count);
    }
    // On: the keys the arpeggiator was holding are no longer its to release, so it lets them go.
    {
        Recorder out;
        Performer p;
        p.configure(arp, out);
        double beat = 10.0;
        p.tick(beat, 0.0, out);
        p.keyOn(39, 0.7f, out);
        p.keyOn(43, 0.7f, out);
        run(p, out, beat, 2.0);
        p.configure(both, out);
        CHECK(out.down() == 0);
        CHECK(!p.tracks(39));
        const size_t count = out.ons().size();
        run(p, out, beat, 4.0);
        CHECK(out.ons().size() == count);
    }
    // The arpeggiator switched off under Chord Follow: the bass notes sound held instead, and end
    // with the keys.
    {
        Recorder out;
        Performer p;
        p.configure(both, out);
        double beat = 10.0;
        p.tick(beat, 0.0, out);
        p.keyOn(39, 0.7f, out);
        p.keyOn(43, 0.7f, out);
        run(p, out, beat, 2.0);
        Performer::Settings follow = both;
        follow.arpeggiate = false;
        p.configure(follow, out);
        CHECK(out.down() == 2);  // root and fifth
        p.keyOff(39, out);
        p.keyOff(43, out);
        CHECK(out.down() == 0);
        CHECK(p.idle() == false);  // still following, with nothing down
        const size_t count = out.ons().size();
        run(p, out, beat, 2.0);
        CHECK(out.ons().size() == count);
    }
}

TEST_CASE("strum: a key waiting its turn when the arpeggiator comes on sounds, so it can be stopped") {
    Recorder out;
    Performer p;
    Performer::Settings s;
    s.strumSeconds = 0.05f;
    p.configure(s, out);
    p.tick(1.0, 1.0, out);
    p.keyOn(40, 0.7f, out);
    p.keyOn(44, 0.7f, out);
    CHECK(out.ons().size() == 1);
    s.arpeggiate = true;
    p.configure(s, out);
    CHECK((out.ons() == std::vector<int>{40, 44}));
    // Neither is the arpeggiator's: the engine stops them itself, and nothing more arrives late.
    CHECK(!p.tracks(40));
    CHECK(!p.tracks(44));
    p.tick(1.0, 2.0, out);
    CHECK(out.ons().size() == 2);
}

TEST_CASE("strum: a chord spreads out, in the order played") {
    Recorder out;
    Performer p;
    Performer::Settings s;
    s.strumSeconds = 0.05f;
    p.configure(s, out);
    p.tick(1.0, 1.0, out);
    p.keyOn(40, 0.7f, out);
    p.keyOn(44, 0.7f, out);
    p.keyOn(47, 0.7f, out);
    CHECK(out.ons().size() == 1);
    p.tick(1.0, 1.06, out);
    CHECK(out.ons().size() == 2);
    p.tick(1.0, 1.11, out);
    CHECK((out.ons() == std::vector<int>{40, 44, 47}));
}

TEST_CASE("strum: a key let go before its turn never sounds or sticks") {
    Recorder out;
    Performer p;
    Performer::Settings s;
    s.strumSeconds = 0.05f;
    p.configure(s, out);
    p.tick(1.0, 1.0, out);
    p.keyOn(40, 0.7f, out);
    p.keyOn(44, 0.7f, out);
    p.keyOff(44, out);
    p.keyOff(40, out);
    p.tick(1.0, 2.0, out);
    CHECK(out.down() == 0);
    CHECK((out.ons() == std::vector<int>{40}));
}

TEST_CASE("chord follow: the root, in the bass, through inversions") {
    Recorder out;
    Performer p;
    Performer::Settings s;
    s.follow = Performer::Follow::Root;
    p.configure(s, out);
    // C/E: E3 G3 C4. The root is C, played as C2 (key 15), not the E the hand has at the bottom.
    p.keyOn(55 - 21 + 0, 0.7f, out);
    p.keyOn(58 - 21 + 0, 0.7f, out);
    p.keyOn(63 - 21 + 0, 0.7f, out);
    const std::vector<int> played = out.ons();
    CHECK(played.back() >= 7);
    CHECK(played.back() < 19);
    CHECK(out.down() == 1);
    p.keyOff(55 - 21, out);
    p.keyOff(58 - 21, out);
    p.keyOff(63 - 21, out);
    CHECK(out.down() == 0);
}

TEST_CASE("chord follow: Root+5+8 feeds the arpeggiator") {
    Recorder out;
    Performer p;
    Performer::Settings s;
    s.follow = Performer::Follow::RootFifthOctave;
    s.arpeggiate = true;
    s.stepsPerBeat = 2;
    p.configure(s, out);
    double beat = 1.0;
    p.keyOn(39, 0.7f, out);  // C4
    p.keyOn(43, 0.7f, out);  // E4
    p.keyOn(46, 0.7f, out);  // G4
    run(p, out, beat, 2.0);
    std::vector<int> played = out.ons();
    std::sort(played.begin(), played.end());
    played.erase(std::unique(played.begin(), played.end()), played.end());
    CHECK(played.size() == 3);
    CHECK(played[2] - played[0] == 12);
    CHECK(played[1] - played[0] == 7);
}

// ---- Looper --------------------------------------------------------------------------------------

namespace {

struct LoopOut final : hk::Looper::Sink {
    std::vector<std::pair<int, int>> events;
    int down = 0;
    void noteOn(int32_t, int32_t key, float) noexcept override {
        events.emplace_back(key, 1);
        ++down;
    }
    void noteOff(int32_t, int32_t key) noexcept override {
        events.emplace_back(key, -1);
        --down;
    }
    void sustain(float) noexcept override {}
};

}  // namespace

TEST_CASE("looper: the first note starts it and the next press closes it") {
    hk::Looper loop(48000.0);
    LoopOut out;
    loop.command(hk::Looper::Command::Next, out);
    CHECK(loop.state() == hk::Looper::State::Armed);
    loop.process(1000, out);  // silence before the first note does not count
    loop.recordNoteOn(0, 40, 0.7f);
    CHECK(loop.state() == hk::Looper::State::Recording);
    loop.process(1000, out);
    loop.recordNoteOff(0, 40);
    loop.process(1000, out);
    loop.command(hk::Looper::Command::Next, out);
    CHECK(loop.state() == hk::Looper::State::Playing);
    CHECK(loop.length() == 2000);

    loop.process(100, out);
    CHECK(out.events.size() == 1);
    loop.process(1000, out);
    CHECK(out.events.size() == 2);
    loop.process(900, out);  // round again
    loop.process(100, out);
    CHECK(out.events.size() == 3);
}

TEST_CASE("looper: a note held across the end does not hang") {
    hk::Looper loop(48000.0);
    LoopOut out;
    loop.command(hk::Looper::Command::Next, out);
    loop.recordNoteOn(0, 40, 0.7f);
    loop.process(1000, out);
    loop.command(hk::Looper::Command::Next, out);  // still held
    loop.process(1000, out);
    CHECK(out.down == 0);
}

TEST_CASE("looper: overdubs join on the next pass, in time order") {
    hk::Looper loop(48000.0);
    LoopOut out;
    loop.command(hk::Looper::Command::Next, out);
    loop.recordNoteOn(0, 40, 0.7f);
    loop.process(500, out);
    loop.recordNoteOff(0, 40);
    loop.process(1500, out);
    loop.command(hk::Looper::Command::Next, out);
    loop.command(hk::Looper::Command::Next, out);
    CHECK(loop.state() == hk::Looper::State::Overdubbing);
    loop.process(1000, out);
    loop.recordNoteOn(1, 50, 0.7f);
    loop.process(200, out);
    loop.recordNoteOff(1, 50);
    loop.process(800, out);  // pass ends
    out.events.clear();
    loop.process(2000, out);
    const std::vector<std::pair<int, int>> expected = {{40, 1}, {40, -1}, {50, 1}, {50, -1}};
    CHECK(out.events == expected);
}

TEST_CASE("looper: an overdub ended with a key still down does not hang") {
    for (const hk::Looper::Command ending : {hk::Looper::Command::Next, hk::Looper::Command::Stop}) {
        hk::Looper loop(48000.0);
        LoopOut out;
        loop.command(hk::Looper::Command::Next, out);
        loop.recordNoteOn(0, 40, 0.7f);
        loop.process(500, out);
        loop.recordNoteOff(0, 40);
        loop.process(1500, out);
        loop.command(hk::Looper::Command::Next, out);  // playing, 2000 frames
        loop.command(hk::Looper::Command::Next, out);  // overdubbing
        loop.process(1000, out);
        loop.recordNoteOn(1, 50, 0.7f);
        loop.process(200, out);
        loop.command(ending, out);  // key 50 is still down
        loop.recordNoteOff(1, 50);  // and comes up afterwards, too late to be recorded
        if (ending == hk::Looper::Command::Stop) loop.command(hk::Looper::Command::Next, out);
        loop.process(ending == hk::Looper::Command::Stop ? 2000 : 800, out);  // to the end of a pass
        out.events.clear();
        out.down = 0;
        for (int pass = 0; pass < 3; ++pass) loop.process(2000, out);
        int ons = 0, offs = 0;
        for (const auto& [key, kind] : out.events) {
            if (key != 50) continue;
            (kind > 0 ? ons : offs) += 1;
        }
        CHECK(ons == 3);
        CHECK(offs == 3);  // each pass ends the note where the overdub ended
        CHECK(out.down == 0);
    }
}

TEST_CASE("looper: stop releases everything, and clear forgets") {
    hk::Looper loop(48000.0);
    LoopOut out;
    loop.command(hk::Looper::Command::Next, out);
    loop.recordNoteOn(0, 40, 0.7f);
    loop.process(1000, out);
    loop.recordNoteOff(0, 40);
    loop.process(1000, out);
    loop.command(hk::Looper::Command::Next, out);
    loop.process(100, out);
    CHECK(out.down == 1);
    loop.command(hk::Looper::Command::Stop, out);
    CHECK(out.down == 0);
    CHECK(loop.state() == hk::Looper::State::Stopped);
    loop.command(hk::Looper::Command::Clear, out);
    CHECK(loop.state() == hk::Looper::State::Empty);
    CHECK(loop.eventCount() == 0);
}

TEST_CASE("playing: the engine loops what was played, and the patch can change under it") {
    hk::Engine engine(48000.0, 256);
    std::vector<float> l(256), r(256);
    const auto energyOver = [&](double seconds) {
        double total = 0.0;
        for (int i = 0; i < static_cast<int>(seconds * 48000.0 / 256.0); ++i) {
            engine.render(l.data(), r.data(), 256);
            for (const float x : l) total += x * x;
        }
        return total;
    };
    engine.loopCommand(hk::Looper::Command::Next);
    energyOver(0.05);
    engine.noteOn(60, 0.8f);
    energyOver(0.3);
    engine.noteOff(60);
    energyOver(0.2);
    engine.loopCommand(hk::Looper::Command::Next);
    energyOver(0.05);
    CHECK(engine.loopState() == static_cast<int32_t>(hk::Looper::State::Playing));
    CHECK(std::abs(engine.loopLengthSeconds() - 0.5) < 0.05);
    energyOver(3.0);  // the first tail dies away; the loop keeps striking
    CHECK(engine.status().activeVoices > 0);
    engine.loopCommand(hk::Looper::Command::Clear);
    energyOver(3.0);
    CHECK(engine.status().activeVoices == 0);
}

TEST_CASE("playing: a loop keeps the bass line a low-note part played") {
    hk::Engine engine(48000.0, 256);
    std::vector<float> l(256), r(256);
    const auto run = [&](double seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 48000.0 / 256.0); ++i) engine.render(l.data(), r.data(), 256);
    };
    hk::PartSettings pedal = engine.partSettings(HK_PART_PEDAL);
    pedal.enabled = true;  // lowest note only, as the Pedal part is by default
    engine.setPart(HK_PART_PEDAL, pedal);
    CHECK(pedal.lowNotePriority);
    run(0.2);
    engine.loopCommand(hk::Looper::Command::Next);
    run(0.1);
    engine.noteOn(40, 0.8f);
    run(0.5);
    CHECK(engine.partStatus(HK_PART_PEDAL).activeVoices == 1);
    engine.noteOff(40);
    run(1.5);
    engine.loopCommand(hk::Looper::Command::Next);  // a two-second loop
    run(1.9);  // the first pass rings out
    int32_t voices = 0;
    for (int i = 0; i < 40; ++i) {  // the second
        run(0.05);
        voices = std::max(voices, engine.partStatus(HK_PART_PEDAL).activeVoices);
    }
    CHECK(voices == 1);
    engine.loopCommand(hk::Looper::Command::Clear);
    run(3.0);
    CHECK(engine.status().activeVoices == 0);
}

TEST_CASE("playing: a sequence going round leaves the player's own pedal down") {
    hk::Engine engine(48000.0, 256);
    std::vector<float> l(256), r(256);
    const auto run = [&](double seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 48000.0 / 256.0); ++i) engine.render(l.data(), r.data(), 256);
    };
    // A second of music with its own pedal, in a file two and a half seconds long.
    const std::vector<hk::TimedMidi> take = {{0, 0x90, 60, 100},    {4800, 0xB0, 64, 127}, {24000, 0x80, 60, 0},
                                             {43200, 0xB0, 64, 0}, {96000, 0x90, 62, 100}, {120000, 0x80, 62, 0}};
    const std::vector<uint8_t> file = hk::encodeMidiFile(take.data(), take.size(), 48000.0);
    CHECK(engine.loadSequence(file.data(), file.size()));
    engine.setPlaybackLoop(true, 0.0, 1.0);
    engine.startPlayback();
    run(0.3);
    CHECK(engine.status().sustain == 1.0f);  // the sequence's pedal
    run(0.65);
    CHECK(engine.status().sustain == 0.0f);  // and it lets go by itself
    engine.setPedal(hk::Pedal::Sustain, 1.0f);  // the player's foot goes down and stays down
    run(2.5);  // round the loop, twice
    CHECK(engine.status().sustain == 1.0f);
    engine.stopPlayback();
    run(0.1);
    CHECK(engine.status().sustain == 1.0f);  // stopping leaves it too
    engine.setPedal(hk::Pedal::Sustain, 0.0f);
    run(0.1);
    CHECK(engine.status().sustain == 0.0f);

    // The other way round: the sequence holds its pedal while the foot comes up.
    engine.setPlaybackLoop(false, 0.0, 0.0);
    engine.startPlayback();
    run(0.3);
    engine.setPedal(hk::Pedal::Sustain, 0.5f);
    run(0.05);
    engine.setPedal(hk::Pedal::Sustain, 0.0f);
    run(0.05);
    CHECK(engine.status().sustain == 1.0f);
    engine.stopPlayback();
    run(0.1);
    CHECK(engine.status().sustain == 0.0f);  // what the sequence held, it lets go of
}

TEST_CASE("playing: the click switched on under the band leaves the band where it is") {
    hk::Engine engine(48000.0, 256);
    std::vector<float> l(256), r(256);
    const auto run = [&](double seconds) {
        for (int i = 0; i < static_cast<int>(seconds * 48000.0 / 256.0); ++i) engine.render(l.data(), r.data(), 256);
    };
    engine.setBandSettings(hk::BandSettings{}, 120.0f);
    engine.playBand();
    run(2.6);  // into the second bar, at two beats a second
    CHECK(engine.bandPlaying());
    const int32_t bar = engine.bandBar(), beat = engine.bandBeat();
    engine.setMetronome(true, 0.5f, 4);
    run(0.1);
    CHECK(engine.bandBar() == bar);
    CHECK(engine.bandBeat() == beat);
    // A take started with the click on does not move it either.
    engine.startCapture();
    run(0.1);
    CHECK(engine.bandBar() == bar);
    CHECK(engine.bandBeat() == beat);
    engine.stopCapture();
    engine.stopBand();
    run(0.1);
}

TEST_CASE("playing: an arpeggio follows the shared tempo") {
    const auto onsets = [](float bpm) {
        hk::Engine engine(48000.0, 256);
        hk::ParameterStore& p = engine.params();
        p.set(hk::ParamId::Instrument, static_cast<float>(HK_INSTRUMENT_SYNTH));
        p.set(hk::ParamId::SynthAttack, 0.001f);
        p.set(hk::ParamId::SynthDecay, 0.02f);
        p.set(hk::ParamId::SynthSustain, 0.0f);
        p.set(hk::ParamId::SynthRelease, 0.01f);
        p.set(hk::ParamId::ReverbMix, 0.0f);
        p.set(hk::ParamId::ArpOn, 1.0f);
        p.set(hk::ParamId::ArpRate, 1.0f);  // 1/8
        p.set(hk::ParamId::Tempo, bpm);
        std::vector<float> l(256), r(256);
        for (int i = 0; i < 40; ++i) engine.render(l.data(), r.data(), 256);
        engine.noteOn(60, 0.8f);
        int count = 0;
        bool sounding = false;
        for (int i = 0; i < 1875; ++i) {  // 10 s
            engine.render(l.data(), r.data(), 256);
            float peak = 0.0f;
            for (const float x : l) peak = std::max(peak, std::abs(x));
            if (peak > 0.002f && !sounding) ++count;
            sounding = peak > 0.0005f;
        }
        return count;
    };
    // Two eighths a beat for ten seconds.
    CHECK_NEAR(onsets(60.0f), 20.0, 2.0);
    CHECK_NEAR(onsets(120.0f), 40.0, 3.0);
}

TEST_CASE("playing: a key held while a tool is turned on still ends") {
    for (const hk::ParamId tool : {hk::ParamId::ArpOn, hk::ParamId::ChordFollow}) {
        hk::Engine engine(48000.0, 256);
        hk::ParameterStore& p = engine.params();
        p.set(hk::ParamId::Instrument, static_cast<float>(HK_INSTRUMENT_SYNTH));
        p.set(hk::ParamId::SynthRelease, 0.02f);
        std::vector<float> l(256), r(256);
        const auto run = [&](int blocks) {
            for (int i = 0; i < blocks; ++i) engine.render(l.data(), r.data(), 256);
        };
        run(10);
        engine.noteOn(60, 0.8f);
        run(10);
        CHECK(engine.status().activeVoices == 1);
        p.set(tool, 1.0f);
        run(10);
        engine.noteOff(60);
        run(200);
        CHECK(engine.status().activeVoices == 0);
    }
}

// ---- Mallets -------------------------------------------------------------------------------------

namespace {

/** Renders a note on a modal type and gives the output. */
std::vector<float> strike(int32_t type, int32_t midi, float velocity, float seconds, float hardness = 0.5f) {
    hk::Engine engine(48000.0, 256);
    hk::ParameterStore& p = engine.params();
    p.set(hk::ParamId::Instrument, static_cast<float>(HK_INSTRUMENT_MODAL));
    p.set(hk::ParamId::ModalType, static_cast<float>(type));
    p.set(hk::ParamId::ModalHardness, hardness);
    p.set(hk::ParamId::ReverbMix, 0.0f);
    std::vector<float> l(256), r(256), out;
    for (int i = 0; i < 4; ++i) engine.render(l.data(), r.data(), 256);
    engine.noteOn(midi, velocity);
    for (int i = 0; i < static_cast<int>(seconds * 48000.0f / 256.0f); ++i) {
        engine.render(l.data(), r.data(), 256);
        for (size_t n = 0; n < 256; ++n) out.push_back(l[n] + r[n]);
    }
    return out;
}

double power(const std::vector<float>& x, size_t from, size_t to) {
    double total = 0.0;
    for (size_t i = from; i < std::min(to, x.size()); ++i) total += x[i] * x[i];
    return total;
}

/** Energy at one frequency, by a single-bin transform. */
double bin(const std::vector<float>& x, double hz) {
    double re = 0.0, im = 0.0;
    for (size_t i = 0; i < x.size(); ++i) {
        re += x[i] * std::cos(2.0 * M_PI * hz * static_cast<double>(i) / 48000.0);
        im += x[i] * std::sin(2.0 * M_PI * hz * static_cast<double>(i) / 48000.0);
    }
    return re * re + im * im;
}

}  // namespace

TEST_CASE("mallets: every type sounds, stays finite and dies away") {
    for (int32_t type = 0; type <= 10; ++type) {
        const std::vector<float> x = strike(type, 60, 0.8f, 1.0f);
        double peak = 0.0;
        for (const float v : x) {
            CHECK(std::isfinite(v));
            peak = std::max(peak, static_cast<double>(std::abs(v)));
        }
        CHECK(peak > 0.01);
        CHECK(peak < 2.0);
        CHECK(power(x, 24000, 48000) < power(x, 0, 24000));
    }
}

TEST_CASE("mallets: a glockenspiel's second mode is not a harmonic") {
    const std::vector<float> x = strike(3, 72, 0.9f, 1.0f, 0.9f);
    const double f = 523.25;
    CHECK(bin(x, 2.76 * f) > 10.0 * bin(x, 2.0 * f));
    CHECK(bin(x, 2.76 * f) > 10.0 * bin(x, 3.0 * f));
}

TEST_CASE("mallets: a vibraphone's bar is tuned to four times its note") {
    const std::vector<float> x = strike(0, 60, 0.9f, 1.0f, 0.9f);
    const double f = 261.63;
    CHECK(bin(x, 4.0 * f) > 10.0 * bin(x, 2.76 * f));
    CHECK(bin(x, 4.0 * f) > 10.0 * bin(x, 3.0 * f));
}

TEST_CASE("mallets: a harder mallet and a harder blow are both brighter") {
    const double f = 523.25;
    const auto brightness = [&](float velocity, float hardness) {
        const std::vector<float> x = strike(0, 72, velocity, 0.5f, hardness);
        return bin(x, 4.0 * f) / bin(x, f);
    };
    CHECK(brightness(0.8f, 0.9f) > 2.0 * brightness(0.8f, 0.1f));
    CHECK(brightness(1.0f, 0.5f) > 1.5 * brightness(0.2f, 0.5f));
}

TEST_CASE("mallets: plucking a string a third along loses every third harmonic") {
    hk::Engine engine(48000.0, 256);
    hk::ParameterStore& p = engine.params();
    p.set(hk::ParamId::Instrument, static_cast<float>(HK_INSTRUMENT_MODAL));
    p.set(hk::ParamId::ModalType, 7.0f);
    p.set(hk::ParamId::ModalHardness, 1.0f);
    p.set(hk::ParamId::ModalPosition, (1.0f / 3.0f - 0.06f) / 0.44f);
    p.set(hk::ParamId::ReverbMix, 0.0f);
    std::vector<float> l(256), r(256), out;
    for (int i = 0; i < 4; ++i) engine.render(l.data(), r.data(), 256);
    engine.noteOn(48, 0.9f);
    for (int i = 0; i < 180; ++i) {
        engine.render(l.data(), r.data(), 256);
        for (size_t n = 0; n < 256; ++n) out.push_back(l[n] + r[n]);
    }
    const double f = 130.81 * std::sqrt(1.0);
    CHECK(bin(out, 2.0 * f) > 20.0 * bin(out, 3.0 * f));
}

TEST_CASE("mallets: the damper stops a vibraphone, and the pedal holds it") {
    const auto after = [](bool pedal) {
        hk::Engine engine(48000.0, 256);
        hk::ParameterStore& p = engine.params();
        p.set(hk::ParamId::Instrument, static_cast<float>(HK_INSTRUMENT_MODAL));
        p.set(hk::ParamId::ReverbMix, 0.0f);
        std::vector<float> l(256), r(256);
        for (int i = 0; i < 4; ++i) engine.render(l.data(), r.data(), 256);
        if (pedal) engine.setPedal(hk::Pedal::Sustain, 1.0f);
        engine.noteOn(60, 0.8f);
        for (int i = 0; i < 40; ++i) engine.render(l.data(), r.data(), 256);
        engine.noteOff(60);
        for (int i = 0; i < 60; ++i) engine.render(l.data(), r.data(), 256);
        double total = 0.0;
        for (const float x : l) total += x * x;
        return total;
    };
    CHECK(after(true) > 100.0 * after(false));
}

// ---- Live Freeze ---------------------------------------------------------------------------------

TEST_CASE("particles: a Live cloud is made of the other parts, and holds when frozen") {
    hk::Engine engine(48000.0, 256);
    const auto presets = hk::factoryPresets();
    int32_t index = -1;
    for (size_t i = 0; i < presets.size(); ++i) {
        if (std::string(presets[i].name) == "Frozen Grand") index = static_cast<int32_t>(i);
    }
    CHECK(index >= 0);
    engine.applyPreset(index);
    std::vector<float> l(256), r(256);
    const auto listen = [&](int blocks) {
        double total = 0.0;
        for (int i = 0; i < blocks; ++i) {
            engine.render(l.data(), r.data(), 256);
            for (const float x : l) total += x * x;
        }
        return total;
    };
    listen(20);
    engine.setPart(HK_PART_MAIN, engine.partSettings(HK_PART_MAIN));
    engine.noteOn(60, 0.9f);
    listen(200);
    engine.noteOff(60);
    engine.partParams(HK_PART_COUPLED)->set(hk::ParamId::ParticleFreeze, 1.0f);
    engine.partParams(HK_PART_MAIN)->set(hk::ParamId::Volume, -60.0f);
    listen(1500);  // the piano has long since been silenced and has died away
    engine.noteOn(60, 0.9f);  // the cloud plays what was frozen; the piano is near silent
    const double frozen = listen(400);
    CHECK(frozen > 1e-9);
}

TEST_CASE("particles: a Live patch sounds alone, and reads only the other parts when they are on") {
    const auto presets = hk::factoryPresets();
    const auto indexOf = [&](const char* name) {
        for (size_t i = 0; i < presets.size(); ++i) {
            if (std::string(presets[i].name) == name) return static_cast<int32_t>(i);
        }
        return -1;
    };
    const auto cloudEnergy = [](hk::Engine& engine) {
        std::vector<float> l(256), r(256);
        for (int i = 0; i < 20; ++i) engine.render(l.data(), r.data(), 256);
        engine.noteOn(60, 0.9f);
        double total = 0.0;
        for (int i = 0; i < 400; ++i) {
            engine.render(l.data(), r.data(), 256);
            for (const float x : l) total += x * x;
        }
        return total;
    };
    for (const char* name : {"Live Cloud", "Long Live Cloud", "Shattered Live", "Octave Live"}) {
        hk::Engine engine(48000.0, 256);
        engine.applyPreset(indexOf(name));
        CHECK(cloudEnergy(engine) > 10.0);
    }
    {
        // Freezing a lone cloud holds nothing, so it must not take the sound away.
        hk::Engine engine(48000.0, 256);
        engine.applyPreset(indexOf("Long Live Cloud"));
        engine.partParams(HK_PART_MAIN)->set(hk::ParamId::ParticleFreeze, 1.0f);
        CHECK(cloudEnergy(engine) > 10.0);
    }
    {
        // With a part on but silent there is nothing to read, and no bell may stand in for it.
        hk::Engine engine(48000.0, 256);
        engine.applyPreset(indexOf("Frozen Grand"));
        engine.partParams(HK_PART_MAIN)->set(hk::ParamId::Volume, -60.0f);
        CHECK(cloudEnergy(engine) < 1.0);
    }
}

TEST_CASE("particles: Freeze holds the buffer, and Memory changes what a cloud reads") {
    using P = hk::ParamId;
    const auto render = [](float freeze, float region) {
        hk::Engine engine(48000.0, 256);
        const auto presets = hk::factoryPresets();
        for (size_t i = 0; i < presets.size(); ++i) {
            if (std::string(presets[i].name) == "Frozen Grand") engine.applyPreset(static_cast<int32_t>(i));
        }
        hk::ParameterStore* cloud = engine.partParams(HK_PART_COUPLED);
        cloud->set(P::ParticleRegion, region);
        std::vector<float> l(256), r(256), out;
        engine.noteOn(48, 0.9f);
        for (int i = 0; i < 100; ++i) engine.render(l.data(), r.data(), 256);
        engine.noteOff(48);
        cloud->set(P::ParticleFreeze, freeze);
        engine.noteOn(72, 0.9f);
        for (int i = 0; i < 300; ++i) {
            engine.render(l.data(), r.data(), 256);
            out.insert(out.end(), l.begin(), l.end());
        }
        return out;
    };
    const std::vector<float> plain = render(0.0f, 1.5f);
    double frozen = 0.0, wider = 0.0;
    const std::vector<float> a = render(1.0f, 1.5f), b = render(0.0f, 0.2f);
    for (size_t i = 0; i < plain.size(); ++i) {
        frozen += std::pow(plain[i] - a[i], 2.0);
        wider += std::pow(plain[i] - b[i], 2.0);
    }
    CHECK(frozen > 1e-9);
    CHECK(wider > 1e-9);
}

// ---- Room, master and microphones ----------------------------------------------------------------

namespace {

/** A note through a setting, left and right channels joined. */
std::vector<float> rendered(std::vector<std::pair<hk::ParamId, float>> settings, int blocks = 300) {
    hk::Engine engine(48000.0, 256);
    for (const auto& [id, value] : settings) engine.params().set(id, value);
    engine.rebuildNow();
    std::vector<float> l(256), r(256), out;
    for (int i = 0; i < 40; ++i) engine.render(l.data(), r.data(), 256);
    engine.noteOn(60, 0.8f);
    for (int i = 0; i < blocks; ++i) {
        engine.render(l.data(), r.data(), 256);
        out.insert(out.end(), l.begin(), l.end());
        out.insert(out.end(), r.begin(), r.end());
    }
    return out;
}

double difference(const std::vector<float>& a, const std::vector<float>& b) {
    double total = 0.0;
    for (size_t i = 0; i < a.size(); ++i) total += (a[i] - b[i]) * (a[i] - b[i]);
    return total;
}

}  // namespace

TEST_CASE("master: everything at its default leaves the sound exactly as it was") {
    using P = hk::ParamId;
    const std::vector<float> plain = rendered({});
    // Set to what they already are: no filter may be switched in by being touched.
    CHECK(difference(plain, rendered({{P::MasterCompressor, 0.0f}, {P::MasterTape, 0.0f}, {P::PartEqMid, 0.0f},
                                      {P::MicDistance, 0.0f}, {P::PartReverbSend, 1.0f}, {P::ReverbType, 0.0f}})) == 0.0);
}

TEST_CASE("master: every reverb type is stable with a long tail") {
    using P = hk::ParamId;
    for (const float type : {1.0f, 2.0f, 3.0f}) {
        const std::vector<float> x = rendered({{P::ReverbType, type}, {P::ReverbMix, 0.9f}, {P::ReverbDecay, 8.0f}}, 800);
        float peak = 0.0f, last = 0.0f;
        for (size_t i = 0; i < x.size(); ++i) {
            CHECK(std::isfinite(x[i]));
            peak = std::max(peak, std::abs(x[i]));
            if (i > x.size() / 2) last = std::max(last, std::abs(x[i]));
        }
        CHECK(peak < 2.0f);
        CHECK(last < peak);
    }
}

TEST_CASE("master: a part's room send of zero keeps it out of the room") {
    using P = hk::ParamId;
    const auto tail = [](float send) {
        hk::Engine engine(48000.0, 256);
        engine.params().set(P::ReverbMix, 0.8f);
        engine.params().set(P::ReverbDecay, 4.0f);
        engine.params().set(P::PartReverbSend, send);
        std::vector<float> l(256), r(256);
        for (int i = 0; i < 40; ++i) engine.render(l.data(), r.data(), 256);
        engine.noteOn(60, 0.8f);
        for (int i = 0; i < 40; ++i) engine.render(l.data(), r.data(), 256);
        engine.noteOff(60);
        for (int i = 0; i < 400; ++i) engine.render(l.data(), r.data(), 256);
        double total = 0.0;
        for (int i = 0; i < 40; ++i) {
            engine.render(l.data(), r.data(), 256);
            for (const float x : l) total += x * x;
        }
        return total;
    };
    CHECK(tail(1.0f) > 100.0 * tail(0.0f));
}

TEST_CASE("master: the compressor lifts soft playing against loud") {
    using P = hk::ParamId;
    const auto spread = [](float amount) {
        const auto level = [&](float velocity) {
            hk::Engine engine(48000.0, 256);
            engine.params().set(P::MasterCompressor, amount);
            std::vector<float> l(256), r(256);
            for (int i = 0; i < 40; ++i) engine.render(l.data(), r.data(), 256);
            engine.noteOn(60, velocity);
            double total = 0.0;
            for (int i = 0; i < 200; ++i) {
                engine.render(l.data(), r.data(), 256);
                for (const float x : l) total += x * x;
            }
            return total;
        };
        return 10.0 * std::log10(level(1.0f) / level(0.2f));
    };
    CHECK(spread(1.0f) < spread(0.0f) - 3.0);
}

TEST_CASE("microphones: further away is darker and narrower") {
    using P = hk::ParamId;
    const auto measure = [](float distance) {
        const std::vector<float> x = rendered({{P::MicDistance, distance}, {P::ReverbMix, 0.0f}});
        double side = 0.0, mid = 0.0, rough = 0.0;
        for (size_t i = 0; i + 256 < x.size() / 2; ++i) {
            const size_t block = i / 256 * 512;
            const float l = x[block + i % 256];
            const float r = x[block + 256 + i % 256];
            side += (l - r) * (l - r);
            mid += (l + r) * (l + r);
            if (i % 256 != 0) rough += std::pow(l - x[block + i % 256 - 1], 2.0f);
        }
        return std::pair(side / mid, rough / mid);
    };
    const auto [closeWidth, closeBright] = measure(-1.0f);
    const auto [farWidth, farBright] = measure(1.0f);
    CHECK(closeWidth > farWidth);
    CHECK(closeBright > farBright);
}

// ---- Guitar ---------------------------------------------------------------------------------------

namespace hk {

/** A guitar with its own parameters, rendered by itself. */
struct GuitarInstrumentHarness {
    ParameterStore params;
    GuitarInstrument instrument;

    explicit GuitarInstrumentHarness(const std::vector<std::pair<ParamId, float>>& settings)
        : instrument(applied(params, settings), 48000.0) {}

    static const ParameterStore& applied(ParameterStore& store, const std::vector<std::pair<ParamId, float>>& settings) {
        for (const auto& [id, value] : settings) store.set(id, value);
        return store;
    }

    std::vector<float> render(float seconds) {
        std::vector<float> out;
        std::array<float, kBlockSize> left{}, right{};
        for (auto block = static_cast<int32_t>(seconds * 48000.0f) / kBlockSize; block > 0; --block) {
            instrument.render(left.data(), right.data());
            out.insert(out.end(), left.begin(), left.end());
        }
        return out;
    }
};

}  // namespace hk

namespace {

constexpr int32_t kE2 = 40 - 21, kE3 = 52 - 21, kE4 = 64 - 21;

std::vector<float> guitar(const std::vector<std::pair<hk::ParamId, float>>& settings, int32_t key, float seconds, float velocity = 0.7f) {
    hk::GuitarInstrumentHarness harness(settings);
    harness.instrument.noteOn(key, velocity);
    return harness.render(seconds);
}

double centroidOf(const std::vector<float>& x) {
    // Mean rate of change against level: higher for brighter sound, and needs no FFT.
    double sum = 0.0, slope = 0.0;
    for (size_t i = 1; i < x.size(); ++i) {
        sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
        const double d = static_cast<double>(x[i] - x[i - 1]);
        slope += d * d;
    }
    return std::sqrt(slope / std::max(sum, 1e-12));
}

double rmsBetween(const std::vector<float>& x, size_t from, size_t to) {
    double sum = 0.0;
    for (size_t i = from; i < std::min(to, x.size()); ++i) sum += static_cast<double>(x[i]) * static_cast<double>(x[i]);
    return std::sqrt(sum / std::max<size_t>(1, std::min(to, x.size()) - from));
}

}  // namespace

TEST_CASE("guitar: each note goes on a string a player would use") {
    using G = hk::GuitarInstrument;
    std::array<bool, G::kStrings> free{};
    CHECK(G::chooseString(40, free) == 0);  // low E is only on the low string
    CHECK(G::chooseString(45, free) == 1);  // open A, not the fifth fret of the low string
    CHECK(G::chooseString(64, free) == 5);  // open top E

    std::array<bool, G::kStrings> topTaken{};
    topTaken[5] = true;
    CHECK(G::chooseString(64, topTaken) == 4);  // the same pitch at the fifth fret of the B string
}

TEST_CASE("guitar: a pluck speaks, rings and is finite") {
    const std::vector<float> x = guitar({}, kE3, 2.0f);
    float peak = 0.0f;
    bool finite = true;
    for (float sample : x) {
        finite = finite && std::isfinite(sample);
        peak = std::max(peak, std::abs(sample));
    }
    CHECK(finite);
    CHECK(peak > 0.01f);
    CHECK(peak < 1.5f);
    CHECK(rmsBetween(x, 0, 24000) > 3.0 * rmsBetween(x, 72000, 96000));  // it decays
    CHECK(rmsBetween(x, 72000, 96000) > 1e-5);                           // and is still ringing
}

TEST_CASE("guitar: a nail is brighter than the flesh of a finger") {
    const std::vector<float> flesh = guitar({{hk::ParamId::GuitarTouch, 0.0f}}, kE3, 0.3f);
    const std::vector<float> nail = guitar({{hk::ParamId::GuitarTouch, 1.0f}}, kE3, 0.3f);
    CHECK(centroidOf(nail) > 1.2 * centroidOf(flesh));
}

TEST_CASE("guitar: plucking by the bridge is brighter than over the neck") {
    const std::vector<float> bridge = guitar({{hk::ParamId::GuitarPosition, 0.0f}}, kE3, 0.3f);
    const std::vector<float> neck = guitar({{hk::ParamId::GuitarPosition, 1.0f}}, kE3, 0.3f);
    CHECK(centroidOf(bridge) > 1.1 * centroidOf(neck));
}

TEST_CASE("guitar: a new note on the same string stops the last one") {
    hk::GuitarInstrumentHarness harness({});
    harness.instrument.noteOn(kE2, 0.7f);
    harness.render(0.2f);
    const int32_t before = harness.instrument.activeVoices();
    harness.instrument.noteOn(kE2 + 1, 0.7f);  // F2 can only be on the low string too
    harness.render(0.2f);
    CHECK(before == 1);
    CHECK(harness.instrument.activeVoices() == 1);
}

TEST_CASE("guitar: a chord holds one note on each of six strings") {
    hk::GuitarInstrumentHarness harness({});
    for (int32_t midi : {40, 47, 52, 56, 59, 64}) harness.instrument.noteOn(midi - 21, 0.6f);
    harness.render(0.1f);
    CHECK(harness.instrument.activeVoices() == 6);
}

TEST_CASE("guitar: lifting a finger stops the note") {
    hk::GuitarInstrumentHarness harness({});
    harness.instrument.noteOn(kE3, 0.7f);
    harness.render(0.2f);
    harness.instrument.noteOff(kE3);
    const std::vector<float> after = harness.render(0.6f);
    CHECK(rmsBetween(after, 0, 2400) > 10.0 * rmsBetween(after, 19200, 28800));
}

TEST_CASE("guitar: low notes ring longer than high ones") {
    const auto tail = [](int32_t key) {
        const std::vector<float> x = guitar({}, key, 2.0f);
        return rmsBetween(x, 86400, 96000) / rmsBetween(x, 480, 4800);
    };
    CHECK(tail(kE2) > tail(kE4 + 12));
}

TEST_CASE("guitar: Off leaves open strings silent, and Resonance wakes them") {
    const std::vector<float> dry = guitar({{hk::ParamId::GuitarResonance, 0.0f}}, kE3, 1.0f);
    const std::vector<float> wet = guitar({{hk::ParamId::GuitarResonance, 1.0f}}, kE3, 1.0f);
    double difference = 0.0;
    for (size_t i = 0; i < dry.size(); ++i) difference += std::abs(static_cast<double>(dry[i] - wet[i]));
    CHECK(difference > 1.0);
}

TEST_CASE("guitar: a microphone hears a different mix at each side, and a piezo does not") {
    const auto correlation = [](float mic) {
        hk::GuitarInstrumentHarness harness({{hk::ParamId::GuitarMic, mic}});
        harness.instrument.noteOn(kE4, 0.7f);
        std::array<float, hk::kBlockSize> left{}, right{};
        double both = 0.0, l2 = 0.0, r2 = 0.0;
        float lastL = 0.0f, lastR = 0.0f;
        for (int32_t block = 0; block < 600; ++block) {
            harness.instrument.render(left.data(), right.data());
            for (size_t n = 0; n < left.size(); ++n) {
                // The difference between samples keeps the highs, where the sides should part.
                const double a = static_cast<double>(left[n] - lastL), b = static_cast<double>(right[n] - lastR);
                lastL = left[n];
                lastR = right[n];
                both += a * b;
                l2 += a * a;
                r2 += b * b;
            }
        }
        return both / std::sqrt(std::max(l2 * r2, 1e-24));
    };
    CHECK(correlation(0.0f) > 0.95);
    CHECK(correlation(1.0f) < 0.6);
}

TEST_CASE("basses: they have four strings, a fourth apart, down to low E") {
    using G = hk::GuitarInstrument;
    const std::array<bool, G::kStrings> free{};
    for (const int32_t type : {2, 3}) {
        CHECK(G::chooseString(28, free, type) == 0);
        CHECK(G::chooseString(33, free, type) == 1);
        CHECK(G::chooseString(43, free, type) == 3);
        CHECK(G::chooseString(55, free, type) == 3);  // high up the G string: there is no fifth string
    }
}

TEST_CASE("basses: a low E sounds where it should, an octave under the guitar's") {
    using P = hk::ParamId;
    const auto strongest = [](const std::vector<std::pair<P, float>>& settings) {
        // How much of the lowest note sits at its own fundamental, against the same note up an octave.
        const std::vector<float> out = guitar(settings, 28 - 21, 1.0f);
        const auto power = [&](double hz) {
            double re = 0.0, im = 0.0;
            for (size_t n = 0; n < out.size(); ++n) {
                const double phase = 2.0 * 3.14159265358979 * hz * static_cast<double>(n) / 48000.0;
                re += static_cast<double>(out[n]) * std::cos(phase);
                im += static_cast<double>(out[n]) * std::sin(phase);
            }
            return re * re + im * im;
        };
        return power(41.2) > 0.01 * power(82.4) ? power(41.2) : 0.0;
    };
    CHECK(strongest({{P::GuitarType, 2.0f}}) > 0.0);
    CHECK(strongest({{P::GuitarType, 3.0f}}) > 0.0);
    // The same key on a guitar has no such note, so it sounds an octave or two up.
    CHECK(strongest({{P::GuitarType, 0.0f}}) == 0.0);
}

TEST_CASE("basses: an electric rings on after a double bass has gone") {
    using P = hk::ParamId;
    const auto tail = [](float type) {
        const std::vector<float> out = guitar({{P::GuitarType, type}}, 33 - 21, 3.0f);
        double last = 0.0, first = 0.0;
        for (size_t n = 0; n < out.size(); ++n) (n < 24000 ? first : last) += static_cast<double>(out[n]) * out[n];
        return last / first;
    };
    CHECK(tail(3.0f) > tail(2.0f));
}

TEST_CASE("basses: changing instrument under a ringing string stays clean") {
    using P = hk::ParamId;
    hk::GuitarInstrumentHarness harness({{P::GuitarType, 0.0f}});
    harness.instrument.noteOn(52 - 21, 0.8f);
    harness.render(0.1f);
    harness.params.set(P::GuitarType, 2.0f);
    harness.instrument.noteOn(28 - 21, 0.8f);
    bool finite = true;
    for (const float x : harness.render(0.2f)) finite = finite && std::isfinite(x) && std::abs(x) < 4.0f;
    CHECK(finite);
}

TEST_CASE("guitar: every factory patch plays") {
    for (const char* name : {"Spanish Cedar", "Spanish Spruce", "Dolce Nylon", "Ponticello Nylon", "Flamenco Nail",
                             "Concert Hall Guitar", "Bossa Nylon", "Close Mic Nylon", "Picked Nylon", "Strummed Spanish",
                             "Stage Piezo Nylon"}) {
        hk::Engine engine(48000.0, hk::kBlockSize);
        const auto presets = hk::factoryPresets();
        int32_t index = -1;
        for (size_t i = 0; i < presets.size(); ++i) {
            if (std::string(presets[i].name) == name) index = static_cast<int32_t>(i);
        }
        CHECK(index >= 0);
        CHECK(engine.applyPreset(index));
        engine.noteOn(60, 0.7f);
        std::vector<float> left(hk::kBlockSize), right(hk::kBlockSize);
        double power = 0.0;
        for (int32_t block = 0; block < 900; ++block) {
            engine.render(left.data(), right.data(), hk::kBlockSize);
            for (float sample : left) power += static_cast<double>(sample) * static_cast<double>(sample);
        }
        if (power <= 1e-4) std::printf("    silent %s\n", name);
        CHECK(power > 1e-4);
    }
}

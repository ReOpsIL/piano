/**
 * @file CompLesson.cpp
 * @brief Voicings that move as little as they can, rhythms a pianist comps in, and a fair judge.
 */
#include "band/CompLesson.h"

#include <algorithm>
#include <cmath>

namespace hk {
namespace {

/** A voicing's notes in semitones above the root. */
struct Shape {
    std::array<int32_t, 4> steps{};
    int32_t count = 0;
};

/** Where the lowest note of a voicing may sit. Below about C3 a third or seventh turns to mud. */
struct Register {
    int32_t low;
    int32_t high;
};

constexpr int32_t kHighest = 79;  ///< G5: a left hand comps below the melody.
constexpr double kWindowBeats = 0.6;    ///< How far from a hit a key still counts towards it.
constexpr double kSpreadSeconds = 0.15;  ///< Keys this close after the first are one chord.

bool isDominant(ChordKind kind) noexcept {
    switch (kind) {
        case ChordKind::Dom7: case ChordKind::Dom9: case ChordKind::Dom13: case ChordKind::Dom7b9:
        case ChordKind::Dom7s9: case ChordKind::Dom7Sus4:
            return true;
        default:
            return false;
    }
}

bool isMajorFamily(ChordKind kind) noexcept {
    return kind == ChordKind::Major || kind == ChordKind::Maj7 || kind == ChordKind::Maj9 || kind == ChordKind::Maj6;
}

/** The colour above the seventh: the ninth, flat or sharp on an altered dominant, the root on a half-diminished. */
int32_t ninthOf(ChordKind kind) noexcept {
    switch (kind) {
        case ChordKind::Dom7b9: return 1;
        case ChordKind::Dom7s9: return 3;
        case ChordKind::HalfDim: return 0;  // a ninth on m7b5 is a step most players leave alone
        default: return 2;
    }
}

Register registerOf(CompVoicing voicing) noexcept {
    switch (voicing) {
        case CompVoicing::Shells: return {41, 53};     // the root from F2 to F3
        case CompVoicing::GuideTones: return {48, 61};
        case CompVoicing::ThreeNote: return {48, 60};
        case CompVoicing::Rootless: return {48, 62};
        case CompVoicing::Triads: return {52, 65};
        default: return {48, 60};
    }
}

/** The forms a voicing comes in: an A form with the third at the bottom, a B form with the seventh. */
int32_t shapesOf(const BandChord& chord, CompVoicing voicing, std::array<Shape, 3>& out) noexcept {
    const ChordTones tones = chordTones(chord.kind);
    const int32_t t = tones.third, f = tones.fifth, s = tones.seventh;
    const int32_t n = ninthOf(chord.kind);
    const bool dominant = isDominant(chord.kind);
    // A dominant takes its thirteenth in place of the fifth, the sound of the style.
    const int32_t inner = dominant ? 9 : f;
    // On top of a B form: the thirteenth (or sixth) on dominant and major, else the fifth; a chord
    // whose seventh is already a sixth takes the ninth.
    const int32_t top = s == 9 ? n : (dominant || isMajorFamily(chord.kind)) ? 9 : f;
    const auto shape = [](std::initializer_list<int32_t> steps) {
        Shape result;
        for (const int32_t step : steps) result.steps[static_cast<size_t>(result.count++)] = step;
        std::sort(result.steps.begin(), result.steps.begin() + result.count);
        return result;
    };
    switch (voicing) {
        case CompVoicing::Shells:
            out[0] = shape({0, t, s});
            out[1] = shape({0, s, t + 12});
            return 2;
        case CompVoicing::GuideTones:
            out[0] = shape({t, s});
            out[1] = shape({s, t + 12});
            return 2;
        case CompVoicing::ThreeNote:
            out[0] = shape({t, s, n + 12});
            out[1] = shape({s, t + 12, top + 12});
            return 2;
        case CompVoicing::Rootless:
            out[0] = shape({t, inner, s, n + 12});
            out[1] = shape({s, n + 12, t + 12, inner + 12});
            return 2;
        case CompVoicing::Triads:
            out[0] = shape({0, t, f});
            out[1] = shape({t, f, 12});
            out[2] = shape({f, 12, t + 12});
            return 3;
        default:
            return 0;
    }
}

/** How far the hand has to move, note by note. With a different number of notes, by the middle. */
double movement(const CompVoice& from, const CompVoice& to) noexcept {
    if (from.count == to.count) {
        double sum = 0.0;
        for (int32_t i = 0; i < to.count; ++i) {
            sum += std::abs(from.notes[static_cast<size_t>(i)] - to.notes[static_cast<size_t>(i)]);
        }
        return sum;
    }
    const auto middle = [](const CompVoice& v) {
        return 0.5 * (v.notes[0] + v.notes[static_cast<size_t>(v.count - 1)]);
    };
    return std::abs(middle(from) - middle(to)) * to.count;
}

/** Where an off-beat falls with the swing in. */
double swung(double beat, double swing) noexcept {
    const double whole = std::floor(beat);
    return std::abs(beat - whole - 0.5) < 1e-6 ? whole + swing : beat;
}

}  // namespace

CompVoice voiceComp(const BandChord& chord, CompVoicing voicing, const CompVoice& previous) noexcept {
    std::array<Shape, 3> shapes{};
    const int32_t forms = shapesOf(chord, voicing, shapes);
    const Register reg = registerOf(voicing);
    const double centre = 0.5 * (reg.low + reg.high);
    CompVoice best;
    double bestCost = 1e30;
    for (int32_t form = 0; form < forms; ++form) {
        const Shape& shape = shapes[static_cast<size_t>(form)];
        for (int32_t base = chord.root; base < 108; base += 12) {
            const int32_t lowest = base + shape.steps[0];
            if (lowest < reg.low) continue;
            if (lowest > reg.high) break;
            if (base + shape.steps[static_cast<size_t>(shape.count - 1)] > kHighest) continue;
            CompVoice candidate;
            candidate.count = shape.count;
            for (int32_t i = 0; i < shape.count; ++i) {
                candidate.notes[static_cast<size_t>(i)] = static_cast<int8_t>(base + shape.steps[static_cast<size_t>(i)]);
            }
            // Move as little as possible, with a gentle pull to the middle so a long progression
            // does not creep up or down the keyboard.
            const double pull = 0.35 * std::abs(lowest - centre);
            const double cost = (previous.count > 0 ? movement(previous, candidate) : 0.0) + pull;
            if (cost < bestCost) {
                bestCost = cost;
                best = candidate;
            }
        }
    }
    return best;
}

void voiceChart(const BandChart& chart, CompVoicing voicing, int32_t firstBar, std::span<CompVoice> out) noexcept {
    const int32_t count = std::min(chart.count, static_cast<int32_t>(out.size()));
    for (int32_t s = 0; s < count; ++s) out[static_cast<size_t>(s)] = {};
    if (count == 0 || voicing == CompVoicing::Off) return;
    // The chord sounding as the first bar begins, as Band::chordsOfBar finds it.
    int32_t start = 0;
    for (int32_t s = 0; s < count; ++s) {
        const BandChart::Slot& slot = chart.slots[static_cast<size_t>(s)];
        if (slot.bar > firstBar || (slot.bar == firstBar && slot.position > 1e-4f)) break;
        start = s;
    }
    CompVoice previous{};
    for (int32_t i = 0; i < count; ++i) {
        const int32_t s = (start + i) % count;
        previous = voiceComp(chart.slots[static_cast<size_t>(s)].chord, voicing, previous);
        out[static_cast<size_t>(s)] = previous;
    }
}

void CompLesson::reset() noexcept {
    count_ = 0;
    last_ = {};
    lastChordAt_ = -1e9;
    sentUntil_ = -1e9;
    held_.fill(false);
    score_ = {};
    lastScore_ = {};
    scorePass_ = -1;
}

void CompLesson::dropUnsent(double from) noexcept {
    int32_t kept = 0;
    for (int32_t i = 0; i < count_; ++i) {
        const CompHit& hit = hits_[static_cast<size_t>(i)];
        if (hit.sent || hit.at < from) hits_[static_cast<size_t>(kept++)] = hit;
    }
    count_ = kept;
    last_ = kept > 0 ? hits_[static_cast<size_t>(kept - 1)].voice : CompVoice{};
    lastChordAt_ = kept > 0 ? hits_[static_cast<size_t>(kept - 1)].chordAt : -1e9;
}

double CompLesson::lastSentAt() const noexcept {
    for (int32_t i = count_ - 1; i >= 0; --i) {
        if (hits_[static_cast<size_t>(i)].sent) return hits_[static_cast<size_t>(i)].at;
    }
    return -1e9;
}

void CompLesson::add(const CompHit& hit) noexcept {
    if (count_ == kHits) {
        // Full: the oldest goes. Planning keeps only a few bars, so this is long past.
        std::move(hits_.begin() + 1, hits_.end(), hits_.begin());
        --count_;
    }
    if (count_ > 0) {
        // A chord stops where the next begins, with a breath between.
        CompHit& before = hits_[static_cast<size_t>(count_ - 1)];
        if (!before.sent) before.length = std::max(0.1, std::min(before.length, hit.at - before.at - 0.06));
    }
    hits_[static_cast<size_t>(count_++)] = hit;
}

void CompLesson::planBar(double barStart, int32_t beats, std::span<const CompChange> changes, const CompChange& next,
                         const BandChart& chart, CompVoicing voicing, CompRhythm rhythm, double swing, int32_t pass,
                         bool first) noexcept {
    if (changes.empty() || voicing == CompVoicing::Off) return;
    const auto bar = static_cast<double>(beats);
    struct Planned {
        double at;
        double length;
        const CompChange* change;
        bool pushed;
        float velocity;
    };
    std::array<Planned, 24> plan{};
    int32_t planned = 0;
    const auto chordAt = [&](double t) -> const CompChange& {
        const CompChange* found = &changes[0];
        for (const CompChange& change : changes) {
            if (change.at <= t + 1e-6) found = &change;
        }
        return *found;
    };
    const auto put = [&](double at, double length, const CompChange& change, bool pushed, float velocity) {
        if (planned < static_cast<int32_t>(plan.size())) plan[static_cast<size_t>(planned++)] = {at, length, &change, pushed, velocity};
    };

    switch (rhythm) {
        case CompRhythm::OnTheChange:
            for (const CompChange& change : changes) put(change.at, bar - change.at, change, false, 0.5f);
            break;
        case CompRhythm::Charleston:
            // Dotted quarter, then a short one on the and of two.
            put(0.0, 1.25, chordAt(0.0), false, 0.54f);
            if (beats >= 3) put(1.5, 0.45, chordAt(1.5), false, 0.48f);
            break;
        case CompRhythm::TwoAndFour:
            for (int32_t b = 1; b < beats; b += beats % 2 == 0 ? 2 : 1) put(b, 0.45, chordAt(b), false, 0.46f);
            break;
        case CompRhythm::Anticipate:
            // Every new chord half a beat early, ringing on: the push that makes a band swing.
            if (first) put(0.0, bar, changes[0], false, 0.52f);
            for (const CompChange& change : changes) {
                if (change.fresh && change.at > 0.0) put(change.at - 0.5, bar, change, true, 0.56f);
            }
            put(bar - 0.5, bar, next, true, 0.56f);
            break;
        default:
            break;
    }
    if (rhythm != CompRhythm::Anticipate) {
        // A chord the rhythm missed gets a hit of its own where it begins.
        for (size_t i = 0; i < changes.size(); ++i) {
            const double from = changes[i].at;
            const double to = i + 1 < changes.size() ? changes[i + 1].at : bar;
            bool covered = false;
            for (int32_t p = 0; p < planned; ++p) {
                covered = covered || (plan[static_cast<size_t>(p)].at >= from - 1e-6 && plan[static_cast<size_t>(p)].at < to - 1e-6);
            }
            if (!covered) put(from, std::min(1.0, to - from), changes[i], false, 0.5f);
        }
    }
    std::sort(plan.begin(), plan.begin() + planned, [](const Planned& a, const Planned& b) { return a.at < b.at; });

    for (int32_t p = 0; p < planned; ++p) {
        const Planned& item = plan[static_cast<size_t>(p)];
        CompHit hit;
        hit.at = barStart + swung(item.at, swing);
        // Too late to play: planned again after it was due.
        if (hit.at <= sentUntil_) continue;
        hit.length = item.length;
        const bool isNext = item.change == &next;
        hit.chordAt = barStart + (isNext ? bar : 0.0) + item.change->at;
        hit.chord = item.change->chord;
        hit.voice = voiceComp(hit.chord, voicing, last_);
        const auto slot = static_cast<size_t>(std::clamp(item.change->slot, 0, std::max(chart.count - 1, 0)));
        hit.name = chart.slots[slot].name;
        hit.velocity = item.velocity;
        hit.pass = pass;
        hit.pushed = item.pushed;
        hit.fresh = (item.change->fresh || first) && std::abs(hit.chordAt - lastChordAt_) > 1e-6;
        last_ = hit.voice;
        lastChordAt_ = hit.chordAt;
        add(hit);
    }
}

void CompLesson::planEnding(double at, double length, const BandChord& chord, const char* name, CompVoicing voicing,
                            int32_t pass) noexcept {
    if (voicing == CompVoicing::Off) return;
    CompHit hit;
    hit.at = at;
    hit.length = length;
    hit.chordAt = at;
    hit.chord = chord;
    hit.voice = voiceComp(chord, voicing, last_);
    for (size_t i = 0; name != nullptr && name[i] != '\0' && i + 1 < hit.name.size(); ++i) hit.name[i] = name[i];
    hit.velocity = 0.55f;
    hit.pass = pass;
    hit.fresh = true;
    last_ = hit.voice;
    lastChordAt_ = at;
    add(hit);
}

void CompLesson::hear(int32_t midi, bool down, double position, double beatSeconds) noexcept {
    if (midi < 0 || midi >= static_cast<int32_t>(held_.size())) return;
    held_[static_cast<size_t>(midi)] = down;
    if (!down) return;
    const double spread = kSpreadSeconds / std::max(beatSeconds, 1e-3);
    // The nearest hit still open: not judged, and either untouched or begun only a moment ago.
    CompHit* nearest = nullptr;
    double distance = kWindowBeats;
    for (int32_t i = 0; i < count_; ++i) {
        CompHit& hit = hits_[static_cast<size_t>(i)];
        if (hit.grade != CompGrade::Coming) continue;
        if (hit.onset >= 0.0 && position - hit.onset > spread) continue;
        const double d = std::abs(position - hit.at);
        if (d <= distance) {
            distance = d;
            nearest = &hit;
        }
    }
    if (nearest == nullptr) return;
    if (nearest->onset < 0.0) {
        nearest->onset = position;
        nearest->timingMs = static_cast<float>((position - nearest->at) * beatSeconds * 1000.0);
    }
    if (nearest->playedCount < static_cast<int32_t>(nearest->played.size())) {
        nearest->played[static_cast<size_t>(nearest->playedCount++)] = static_cast<int8_t>(midi);
    }
}

void CompLesson::grade(CompHit& hit) const noexcept {
    const CompVoice& voice = hit.voice;
    if (voice.count == 0) {
        hit.grade = CompGrade::Passed;
        return;
    }
    uint32_t target = 0;
    for (int32_t i = 0; i < voice.count; ++i) target |= 1u << (voice.notes[static_cast<size_t>(i)] % 12);
    const uint32_t allowed = target | chordClasses(hit.chord);
    // Only the hand that comps counts: within an octave of the voicing, so the same notes an octave
    // up still count, and a melody higher or a bass note lower is left alone.
    const int32_t low = voice.notes[0] - 12;
    const int32_t high = voice.notes[static_cast<size_t>(voice.count - 1)] + 12;

    std::array<bool, 128> played{};
    for (int32_t i = 0; i < hit.playedCount; ++i) played[static_cast<size_t>(hit.played[static_cast<size_t>(i)])] = true;
    // A note the two chords share can be held over rather than struck again, as it should be.
    for (int32_t i = 0; i < voice.count; ++i) {
        const auto note = static_cast<size_t>(voice.notes[static_cast<size_t>(i)]);
        if (held_[note]) played[note] = true;
    }
    int32_t wrong = 0;
    uint32_t classes = 0;
    for (int32_t midi = std::max(low, 0); midi <= std::min(high, 127); ++midi) {
        if (!played[static_cast<size_t>(midi)]) continue;
        const uint32_t bit = 1u << (midi % 12);
        classes |= bit;
        if ((allowed & bit) == 0) ++wrong;
    }
    bool exact = true;
    for (int32_t i = 0; i < voice.count; ++i) exact = exact && played[static_cast<size_t>(voice.notes[static_cast<size_t>(i)])];
    int32_t missing = 0;
    for (int32_t c = 0; c < 12; ++c) {
        if ((target >> c & 1u) != 0 && (classes >> c & 1u) == 0) ++missing;
    }
    if (wrong == 0 && exact) {
        hit.grade = CompGrade::Right;
    } else if (wrong == 0 && missing == 0) {
        hit.grade = CompGrade::RightNotes;
    } else if (missing + wrong <= 1) {
        hit.grade = CompGrade::Close;
    } else {
        hit.grade = CompGrade::Wrong;
    }
}

void CompLesson::tally(const CompHit& hit) noexcept {
    if (hit.grade == CompGrade::Passed || hit.grade == CompGrade::Coming) return;
    if (hit.pass > scorePass_) {
        if (scorePass_ >= 0) lastScore_ = score_;
        score_ = {};
        scorePass_ = hit.pass;
    }
    CompScore& score = hit.pass == scorePass_ ? score_ : lastScore_;
    ++score.judged;
    if (hit.grade == CompGrade::Right || hit.grade == CompGrade::RightNotes) ++score.right;
    if (hit.grade != CompGrade::Missed && std::abs(hit.timingMs) <= kOnTimeMs) ++score.onTime;
}

void CompLesson::judge(double position, double beatSeconds, bool yourTurn) noexcept {
    const double spread = kSpreadSeconds / std::max(beatSeconds, 1e-3);
    for (int32_t i = 0; i < count_; ++i) {
        CompHit& hit = hits_[static_cast<size_t>(i)];
        if (hit.grade != CompGrade::Coming) continue;
        if (hit.onset >= 0.0) {
            if (position - hit.onset <= spread) continue;
            grade(hit);
        } else {
            if (position <= hit.at + kWindowBeats) continue;
            hit.grade = yourTurn ? CompGrade::Missed : CompGrade::Passed;
        }
        tally(hit);
    }
    // What has scrolled well past is forgotten.
    int32_t kept = 0;
    for (int32_t i = 0; i < count_; ++i) {
        const CompHit& hit = hits_[static_cast<size_t>(i)];
        const bool old = hit.sent && hit.grade != CompGrade::Coming && hit.at + hit.length < position - 8.0;
        if (!old) hits_[static_cast<size_t>(kept++)] = hit;
    }
    count_ = kept;
}

}  // namespace hk

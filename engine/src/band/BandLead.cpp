/**
 * @file BandLead.cpp
 * @brief Writes the head once per chart, and the solos as they go, a bar at a time.
 */
#include "band/BandLead.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <initializer_list>
#include <string_view>

namespace hk {
namespace {

constexpr int8_t kNoStep = INT8_MIN;   ///< A solo note worked out from the line, not replayed.
constexpr int8_t kFirstStep = INT8_MAX;  ///< The first note of a replayed motif: it starts afresh.

uint32_t bits(std::initializer_list<int32_t> steps) noexcept {
    uint32_t mask = 0;
    for (const int32_t step : steps) mask |= 1u << step;
    return mask;
}

int32_t classOf(int32_t midi) noexcept { return ((midi % 12) + 12) % 12; }

bool has(uint32_t mask, int32_t midi) noexcept { return ((mask >> classOf(midi)) & 1u) != 0; }

/** `steps` notes of `mask` up (or down) from `from`. */
int32_t stepAlong(int32_t from, int32_t steps, uint32_t mask) noexcept {
    if (mask == 0) return from + steps;
    const int32_t dir = steps >= 0 ? 1 : -1;
    int32_t p = from;
    for (int32_t i = 0; i < std::abs(steps); ++i) {
        int32_t guard = 0;
        do {
            p += dir;
        } while (!has(mask, p) && ++guard < 12);
    }
    return p;
}

/** The note of `mask` nearest `target`; a tie goes `dir`. */
int32_t nearestIn(int32_t target, uint32_t mask, int32_t dir) noexcept {
    if (mask == 0 || has(mask, target)) return target;
    const int32_t sign = dir >= 0 ? 1 : -1;
    for (int32_t d = 1; d < 12; ++d) {
        if (has(mask, target + sign * d)) return target + sign * d;
        if (has(mask, target - sign * d)) return target - sign * d;
    }
    return target;
}

/** The next note of `mask` from `from` going `dir`, not `from` itself. */
int32_t nextIn(int32_t from, uint32_t mask, int32_t dir) noexcept {
    const int32_t sign = dir >= 0 ? 1 : -1;
    if (mask == 0) return from + sign;
    for (int32_t d = 1; d <= 12; ++d) {
        if (has(mask, from + sign * d)) return from + sign * d;
    }
    return from;
}

/** Moved by octaves into lo..hi (at least an octave apart). */
int32_t fold(int32_t p, int32_t lo, int32_t hi) noexcept {
    while (p < lo) p += 12;
    while (p > hi) p -= 12;
    return p;
}

uint32_t mix(uint32_t h, uint32_t v) noexcept {
    h ^= v + 0x9E3779B9u + (h << 6) + (h >> 2);
    h *= 0x85EBCA6Bu;
    return h ^ (h >> 13);
}

/** A choice from `weights`, by one uniform draw. */
template <size_t N>
int32_t choose(const std::array<float, N>& weights, float draw) noexcept {
    float total = 0.0f;
    for (const float w : weights) total += std::max(w, 0.0f);
    float at = draw * total;
    for (size_t i = 0; i < N; ++i) {
        at -= std::max(weights[i], 0.0f);
        if (at <= 0.0f && weights[i] > 0.0f) return static_cast<int32_t>(i);
    }
    for (size_t i = N; i-- > 0;) {
        if (weights[i] > 0.0f) return static_cast<int32_t>(i);
    }
    return 0;
}

}  // namespace

// ---- Shared ------------------------------------------------------------------------------------

void BandLead::reset(uint32_t seed, LeadMode mode) noexcept {
    seed_ = seed;
    mode_ = mode;
    solo_.seed(mix(seed, 0x51A0u));
    touch_.seed(mix(seed, 0x70C4u));
    // A pianist's right hand from middle C; a single line may go a little lower, as vibes and a
    // guitar do. Nothing above C6, where a line turns shrill over hours of listening.
    if (mode == LeadMode::Line) {
        lo_ = 55;
        hi_ = 82;
        centre_ = 67;
    } else {
        lo_ = 60;
        hi_ = 84;
        centre_ = 70;
    }
    built_ = false;
    anchor_.fill(-1);
    headPitch_ = headCentre_ = centre_;
    qHead_ = qCount_ = qEnd_ = 0;
    last_ = LeadSection::Rest;
    pitch_ = centre_;
    dir_ = 1;
    target_ = -1;
    memoryValid_ = false;
    memoryUnits_ = 0;
    recording_ = false;
    lastPitch_ = centre_;
    shellCentre_ = 54;
}

void BandLead::setGrid(const BandStyle& style, double swing) noexcept {
    beats_ = std::clamp(style.beatsPerBar, 1, kMaxUnits / 3);
    units_ = style.stepsPerBeat == 3 ? 3 : 2;
    swing_ = units_ == 2 ? std::clamp(swing, 0.5, 0.75) : 0.5;
    const std::string_view family(style.family);
    if (family == "Latin") {
        idiom_ = Idiom::Latin;
    } else if (family == "Blues") {
        idiom_ = Idiom::Blues;
    } else if (family == "Jazz") {
        // Bossa and samba sit in the jazz family but are played straight, the Latin way.
        idiom_ = style.swing < 0.55f ? Idiom::Latin : Idiom::Jazz;
    } else {
        idiom_ = Idiom::Plain;
    }
    switch (idiom_) {
        case Idiom::Jazz: sigma_ = 0.35f; chromatic_ = 0.3f; break;
        case Idiom::Blues: sigma_ = 0.25f; chromatic_ = 0.15f; break;
        case Idiom::Latin: sigma_ = 0.7f; chromatic_ = 0.12f; break;
        case Idiom::Plain: sigma_ = style.stepsPerBeat == 4 ? 0.5f : 0.3f; chromatic_ = 0.0f; break;
    }
}

double BandLead::unitBeat(int32_t unit) const noexcept {
    const int32_t beat = unit / units_;
    const int32_t sub = unit % units_;
    const double offset = units_ == 3 ? sub / 3.0 : (sub != 0 ? swing_ : 0.0);
    return beat + offset;
}

uint32_t BandLead::scaleOf(const BandChord& chord) const noexcept {
    uint32_t steps = chordScale(chord.kind);
    if (idiom_ == Idiom::Plain) {
        // Pop, rock, soul and folk melodies keep to the pentatonic: no note rubs against the chord.
        switch (chord.kind) {
            case ChordKind::Minor: case ChordKind::Min7: case ChordKind::Min9: case ChordKind::Min6:
                steps = bits({0, 3, 5, 7, 10});
                break;
            case ChordKind::Dom7: case ChordKind::Dom9: case ChordKind::Dom13: steps = bits({0, 2, 4, 7, 10}); break;
            case ChordKind::Dom7Sus4: steps = bits({0, 2, 5, 7, 10}); break;
            case ChordKind::Major: case ChordKind::Maj7: case ChordKind::Maj9: case ChordKind::Maj6:
                steps = bits({0, 2, 4, 7, 9});
                break;
            case ChordKind::Sus4: steps = bits({0, 2, 5, 7, 9}); break;
            default: break;
        }
    }
    uint32_t mask = rotateClasses(steps, chord.root);
    // The blues lean on the home key's blues scale whatever the chord, as a blues player does.
    if (idiom_ == Idiom::Blues) mask |= rotateClasses(bits({0, 3, 5, 6, 7, 10}), home_);
    return mask;
}

uint32_t BandLead::tonesOf(const BandChord& chord) const noexcept {
    uint32_t mask = chordClasses(chord);
    if (idiom_ != Idiom::Plain) {
        // A ninth is as much a chord tone as the root to a jazz player, on chords that take one.
        switch (chord.kind) {
            case ChordKind::Maj7: case ChordKind::Min7: case ChordKind::Dom7: case ChordKind::Maj9:
            case ChordKind::Min9: case ChordKind::Dom9: case ChordKind::Dom13: case ChordKind::Maj6:
            case ChordKind::Min6:
                mask |= rotateClasses(1u << 2, chord.root);
                break;
            default: break;
        }
    }
    return mask;
}

BandChord BandLead::chordAt(const BandChart& chart, int32_t bar, float through) noexcept {
    if (chart.count == 0) return {};
    const int32_t bars = std::max(chart.bars, 1);
    const int32_t at = ((bar % bars) + bars) % bars;
    int32_t found = 0;
    for (int32_t s = 0; s < chart.count; ++s) {
        const BandChart::Slot& slot = chart.slots[static_cast<size_t>(s)];
        if (slot.bar > at || (slot.bar == at && slot.position > through + 1e-4f)) break;
        found = s;
    }
    return chart.slots[static_cast<size_t>(found)].chord;
}

BandChord BandLead::chordIn(const LeadBar& bar, const BandChart& chart, int32_t unit) const noexcept {
    if (bar.held != nullptr) return *bar.held;
    const int32_t perBar = beats_ * units_;
    const int32_t barsOn = unit >= 0 ? unit / perBar : -1;
    const int32_t inBar = unit - barsOn * perBar;
    const auto through = static_cast<float>(unitBeat(inBar) / beats_);
    return chordAt(chart, bar.chartBar + barsOn, through);
}

bool BandLead::beatCell(char* out, Rng& rng, float rho, float sigma, bool sounding, bool downbeat) const noexcept {
    // One beat at a time, so every rhythm sits on the beat the band counts. A cell that holds a
    // note on ('.') is only possible with one sounding.
    const float on = downbeat ? 1.5f : 1.0f;
    const float hold = sounding ? 1.0f : 0.0f;
    const char* text = nullptr;
    if (units_ == 2) {
        static constexpr std::array<const char*, 7> kCells = {"x.", "xx", ".x", "_x", "..", "x_", "__"};
        const std::array<float, 7> weights = {0.55f * on, 0.1f + 1.4f * rho * rho, hold * sigma * 0.5f,
                                              0.08f + 0.25f * sigma, hold * 0.6f * (1.0f - rho), 0.08f, 0.12f * (1.0f - rho)};
        text = kCells[static_cast<size_t>(choose(weights, rng.uniform()))];
    } else {
        static constexpr std::array<const char*, 8> kCells = {"x..", "x.x", "xxx", "_xx", "..x", "...", "__x", "___"};
        const std::array<float, 8> weights = {0.5f * on, 0.25f + 0.3f * rho, 0.05f + 0.8f * rho * rho, 0.08f + 0.2f * sigma,
                                              hold * 0.4f * sigma, hold * 0.5f * (1.0f - rho), 0.1f, 0.12f * (1.0f - rho)};
        text = kCells[static_cast<size_t>(choose(weights, rng.uniform()))];
    }
    for (int32_t i = 0; i < units_; ++i) {
        out[i] = text[i];
        if (text[i] == 'x') sounding = true;
        if (text[i] == '_') sounding = false;
    }
    return sounding;
}

float BandLead::touch(float velocity) noexcept {
    return std::clamp(velocity * (0.94f + 0.12f * touch_.uniform()), 0.18f, 0.8f);
}

double BandLead::late(const LeadBar& bar) noexcept {
    // Up to 8 ms either way at full Feel, and a jazz soloist sits a little behind the beat.
    const double feel = static_cast<double>(bar.feel);
    double seconds = feel * 0.008 * (2.0 * static_cast<double>(touch_.uniform()) - 1.0);
    if (idiom_ == Idiom::Jazz) seconds += 0.005 * feel;
    return seconds * static_cast<double>(bar.tempo) / 60.0;
}

// ---- The head ----------------------------------------------------------------------------------

uint32_t BandLead::signatureOf(const BandChart& chart) const noexcept {
    // The chart's shape, not its key: a tune moved to another key keeps its melody.
    const int32_t home = chart.count > 0 ? chart.slots[0].chord.root : 0;
    uint32_t h = mix(0x811C9DC5u, static_cast<uint32_t>(chart.bars));
    h = mix(h, static_cast<uint32_t>(beats_ * 8 + units_));
    for (int32_t s = 0; s < chart.count; ++s) {
        const BandChart::Slot& slot = chart.slots[static_cast<size_t>(s)];
        h = mix(h, static_cast<uint32_t>(classOf(slot.chord.root - home)));
        h = mix(h, static_cast<uint32_t>(slot.chord.kind));
        h = mix(h, static_cast<uint32_t>(slot.bar * 64 + static_cast<int32_t>(slot.position * 48.0f)));
    }
    return h;
}

bool BandLead::samePhrase(const BandChart& chart, int32_t a, int32_t b) const noexcept {
    const int32_t bars = std::max(chart.bars, 1);
    const int32_t startA = a * phraseBars_, startB = b * phraseBars_;
    const int32_t lengthA = std::min(phraseBars_, bars - startA), lengthB = std::min(phraseBars_, bars - startB);
    if (lengthA != lengthB) return false;
    for (int32_t o = 0; o < lengthA; ++o) {
        // Twelve points a bar find any change on a half, a third or a quarter of it.
        for (int32_t k = 0; k < 12; ++k) {
            const float through = static_cast<float>(k) / 12.0f;
            if (!(chordAt(chart, startA + o, through) == chordAt(chart, startB + o, through))) return false;
        }
    }
    return true;
}

void BandLead::writeBar(Shape& shape, int32_t at, char role, bool final, int32_t& h, bool& sounding, int32_t arc,
                        int32_t shift, float rho) noexcept {
    const int32_t perBar = beats_ * units_;
    char* rhythm = &shape.rhythm[static_cast<size_t>(at)];
    int8_t* height = &shape.height[static_cast<size_t>(at)];
    // A step or two at a time, leaning towards where the phrase's arc wants to be.
    const auto walk = [&](int32_t target) {
        const float r = head_.uniform();
        int32_t step = 0;
        if (h < target - 1) {
            step = r < 0.55f ? 1 : r < 0.8f ? 2 : r < 0.9f ? 0 : -1;
        } else if (h > target + 1) {
            step = r < 0.55f ? -1 : r < 0.8f ? -2 : r < 0.9f ? 0 : 1;
        } else {
            step = r < 0.3f ? 1 : r < 0.6f ? -1 : r < 0.72f ? 2 : r < 0.84f ? -2 : r < 0.92f ? 0 : 3;
        }
        h = std::clamp(h + step, -4, 7);
    };
    const auto newBeats = [&](int32_t fromBeat, bool downbeat) {
        for (int32_t b = fromBeat; b < beats_; ++b) {
            char* cell = rhythm + b * units_;
            sounding = beatCell(cell, head_, rho, sigma_, sounding, downbeat && b == 0);
            for (int32_t i = 0; i < units_; ++i) {
                if (cell[i] == 'x') {
                    walk(arc);
                    height[b * units_ + i] = static_cast<int8_t>(h);
                }
            }
        }
    };

    switch (role) {
        case 'M':
        case 'V': {
            // The motif, moved by `shift` steps: as it was, or (V) its first half and a new ending.
            const int32_t keep = role == 'M' ? perBar : std::max(1, beats_ / 2) * units_;
            for (int32_t k = 0; k < keep; ++k) {
                char c = motif_[static_cast<size_t>(k)];
                if (c == '.' && !sounding) c = '_';
                rhythm[k] = c;
                if (c == 'x') {
                    h = std::clamp(motifHeight_[static_cast<size_t>(k)] + shift, -4, 7);
                    height[k] = static_cast<int8_t>(h);
                    sounding = true;
                } else if (c == '_') {
                    sounding = false;
                }
            }
            newBeats(keep / units_, false);
            break;
        }
        case 'N': newBeats(0, true); break;
        default: {
            // The cadence: land, hold, and breathe (or a pickup into the next phrase).
            std::fill(rhythm, rhythm + perBar, '.');
            const char* first = nullptr;
            // Land on the beat, or on two quick notes, or just before the beat; with nothing
            // sounding, a cell that holds on is a rest and a pickup instead.
            const int32_t pick = head_.below(sounding ? 4 : 3);
            const size_t index = static_cast<size_t>(pick == 2 && !sounding ? 3 : pick);
            if (units_ == 2) {
                static constexpr std::array<const char*, 4> kFirst = {"x.", "xx", ".x", "_x"};
                first = final ? (head_.uniform() < 0.5f ? "x." : "xx") : kFirst[index];
            } else {
                static constexpr std::array<const char*, 4> kFirst = {"x..", "x.x", "..x", "_.x"};
                first = final ? "x.." : kFirst[index];
            }
            int32_t landing = -1;
            for (int32_t i = 0; i < units_; ++i) {
                rhythm[i] = first[i];
                if (first[i] == 'x') landing = i;
            }
            if (first[units_ - 1] == 'x' && first[0] == 'x' && beats_ > 1) {
                // Two quick notes on one: the second lands on two.
                rhythm[units_] = 'x';
                landing = units_;
            }
            if (rhythm[0] == '.' && !sounding) rhythm[0] = '_';
            if (!final && beats_ >= 3) {
                char* last = rhythm + (beats_ - 1) * units_;
                const bool pickup = head_.uniform() < 0.45f;
                for (int32_t i = 0; i < units_; ++i) last[i] = '_';
                if (pickup) last[units_ - 1] = 'x';
            }
            for (int32_t k = 0; k < perBar; ++k) {
                if (rhythm[k] != 'x') continue;
                if (k < landing) {
                    walk(arc);
                } else if (k == landing) {
                    static constexpr std::array<int32_t, 3> kLand = {0, -1, 2};
                    h = final ? 0 : std::clamp(arc + kLand[static_cast<size_t>(head_.below(3))], -4, 7);
                } else {
                    h = std::clamp(h + (head_.uniform() < 0.5f ? 1 : -1), -4, 7);  // a pickup
                }
                height[k] = static_cast<int8_t>(h);
            }
            sounding = rhythm[perBar - 1] != '_';
            break;
        }
    }
}

void BandLead::buildHead(const BandChart& chart, float busy, float tempo) noexcept {
    signature_ = signatureOf(chart);
    built_ = true;
    builtBeats_ = beats_;
    builtUnits_ = units_;
    head_.seed(mix(signature_, seed_ * 0x9E3779B1u + 1u));
    home_ = chart.count > 0 ? chart.slots[0].chord.root : 0;

    const int32_t bars = std::max(chart.bars, 1);
    phraseBars_ = bars >= 8 && bars % 4 == 0 ? 4 : bars % 4 == 0 ? 2 : bars % 3 == 0 ? 3 : bars % 2 == 0 ? 2 : 1;
    phrases_ = std::min((bars + phraseBars_ - 1) / phraseBars_, kMaxPhrases);
    const int32_t base = mode_ == LeadMode::Line ? 67 : 70;
    centre_ = base + head_.below(5) - 2;

    // A melody has fewer notes than a solo, and fewer still at a fast tempo, where a tune moves in
    // quarters and halves.
    float rho = std::clamp(0.2f + 0.3f * busy, 0.1f, 0.55f);
    if (tempo > 170.0f) {
        rho *= 0.45f;
    } else if (tempo > 140.0f) {
        rho *= 0.7f;
    } else if (tempo < 85.0f) {
        rho = std::min(rho + 0.08f, 0.55f);
    }

    // The motif: one bar, two notes at least, and space in it.
    const int32_t perBar = beats_ * units_;
    for (int32_t tries = 0; tries < 8; ++tries) {
        bool sounding = false;
        for (int32_t b = 0; b < beats_; ++b) {
            sounding = beatCell(&motif_[static_cast<size_t>(b * units_)], head_, rho + 0.1f, sigma_, sounding, b == 0);
        }
        const auto notes = std::count(motif_.begin(), motif_.begin() + perBar, 'x');
        if (notes >= 2 && notes <= perBar - 2) break;
    }
    if (std::count(motif_.begin(), motif_.begin() + perBar, 'x') < 2) {
        std::fill(motif_.begin(), motif_.begin() + perBar, '.');
        motif_[0] = 'x';
        motif_[static_cast<size_t>((beats_ / 2) * units_)] = 'x';
    }
    int32_t h = 0;
    bool first = true;
    for (int32_t k = 0; k < perBar; ++k) {
        if (motif_[static_cast<size_t>(k)] != 'x') continue;
        if (!first) {
            const float r = head_.uniform();
            h += r < 0.3f ? 1 : r < 0.6f ? -1 : r < 0.75f ? 2 : r < 0.85f ? -2 : r < 0.92f ? 3 : r < 0.97f ? 0 : -3;
            h = std::clamp(h, -3, 5);
        }
        first = false;
        motifHeight_[static_cast<size_t>(k)] = static_cast<int8_t>(h);
    }

    for (int32_t p = 0; p < phrases_; ++p) {
        source_[static_cast<size_t>(p)] = static_cast<int8_t>(p);
        // Over the same chords as an earlier phrase, the tune plays that phrase again: AABA.
        for (int32_t q = 0; q < p; ++q) {
            if (source_[static_cast<size_t>(q)] == q && samePhrase(chart, p, q)) {
                source_[static_cast<size_t>(p)] = static_cast<int8_t>(q);
                break;
            }
        }
        if (source_[static_cast<size_t>(p)] != p) continue;

        Shape& shape = shapes_[static_cast<size_t>(p)];
        const int32_t length = std::clamp(bars - p * phraseBars_, 1, phraseBars_);
        shape.length = length * perBar;
        const bool final = p == phrases_ - 1;
        const char* roles = "M";
        switch (length) {
            case 1: roles = final ? "C" : (p % 2 == 0 ? "M" : "V"); break;
            case 2: roles = final || p % 2 == 0 ? "MC" : (head_.uniform() < 0.5f ? "VC" : "NC"); break;
            case 3: roles = head_.uniform() < 0.5f ? "MVC" : "MNC"; break;
            default: {
                static constexpr std::array<const char*, 3> kFirst = {"MNMC", "MVNC", "MMNC"};
                // Every phrase opens with the motif, as it was or varied, so the tune is heard as one.
                static constexpr std::array<const char*, 4> kOther = {"VNMC", "MNVC", "MVMC", "VMNC"};
                roles = p == 0 ? kFirst[static_cast<size_t>(head_.below(3))]
                        : final ? "MVNC"
                                : kOther[static_cast<size_t>(head_.below(4))];
                break;
            }
        }
        // A phrase may sit a step or two higher than the first (a bridge climbs), and a motif heard
        // again later in the phrase moves by a step: a sequence.
        static constexpr std::array<int32_t, 4> kLift = {0, 1, 2, -1};
        static constexpr std::array<int32_t, 5> kShift = {0, 1, 2, -1, -2};
        const int32_t lift = p == 0 || final ? 0 : kLift[static_cast<size_t>(head_.below(4))];
        const int32_t shift = kShift[static_cast<size_t>(head_.below(5))];
        static constexpr std::array<std::array<int32_t, 4>, 4> kArc = {{{0, 0, 0, 0}, {1, 0, 0, 0}, {0, 2, 0, 0}, {0, 2, 3, 0}}};
        int32_t height = lift;
        bool sounding = false;
        for (int32_t r = 0; r < length; ++r) {
            const int32_t arc = lift + kArc[static_cast<size_t>(length - 1)][static_cast<size_t>(r)];
            writeBar(shape, r * perBar, roles[r], final, height, sounding, arc, lift + (r == 0 ? 0 : shift), rho);
        }
    }
}

int32_t BandLead::planHead(const LeadBar& bar, const BandChart& chart, std::span<LeadNote> out) noexcept {
    if (!built_ || builtBeats_ != beats_ || builtUnits_ != units_ || signatureOf(chart) != signature_) {
        buildHead(chart, bar.busy, bar.tempo);
    }
    const int32_t bars = std::max(chart.bars, 1);
    const int32_t chartBar = ((bar.chartBar % bars) + bars) % bars;
    // Each time the tune starts from the top it is worked out afresh from the same plan, so the
    // last head is the first one again, even in a new key.
    if (chartBar == 0) {
        anchor_.fill(-1);
        // Home's note nearest the middle of the register, so in another key the tune starts on
        // the same degree and everything after it moves with it.
        headCentre_ = centre_ - 6 + classOf(home_ - (centre_ - 6));
        headPitch_ = headCentre_;
    }
    const int32_t perBar = beats_ * units_;
    int32_t p = chartBar / phraseBars_;
    const int32_t o = chartBar - p * phraseBars_;
    if (p >= phrases_) p %= phrases_;
    const int32_t src = source_[static_cast<size_t>(p)];
    const Shape& shape = shapes_[static_cast<size_t>(src)];

    int32_t& anchor = anchor_[static_cast<size_t>(p)];
    if (anchor < 0) {
        if (src != p && anchor_[static_cast<size_t>(src)] >= 0) {
            anchor = anchor_[static_cast<size_t>(src)];
        } else {
            const BandChord first = bar.held != nullptr ? *bar.held : chordAt(chart, chartBar - o, 0.0f);
            const uint32_t tones = tonesOf(first);
            int32_t a = nearestIn(headPitch_, tones, headPitch_ <= headCentre_ ? 1 : -1);
            if (a > headCentre_ + 6) a = nextIn(a, tones, -1);
            if (a < headCentre_ - 6) a = nextIn(a, tones, 1);
            anchor = fold(a, headCentre_ - 6, headCentre_ + 8);
        }
    }

    int32_t count = 0;
    int32_t previous = 0, previousPitch = -1;
    const int32_t from = o * perBar;
    const int32_t to = std::min(from + perBar, shape.length);
    for (int32_t k = from; k < to && count < static_cast<int32_t>(out.size()); ++k) {
        if (shape.rhythm[static_cast<size_t>(k)] != 'x') continue;
        const int32_t unit = k - from;
        int32_t end = k + 1;
        while (end < shape.length && shape.rhythm[static_cast<size_t>(end)] == '.') ++end;
        const int32_t lengthUnits = end - k;
        const BandChord chord = chordIn(bar, chart, unit);
        const int32_t sub = unit % units_, beat = unit / units_;
        const bool strong = (sub == 0 && (beat == 0 || 2 * beat == beats_)) || lengthUnits >= units_ ||
                            (unit > 0 && !(chord == chordIn(bar, chart, unit - 1)));
        const int32_t h = shape.height[static_cast<size_t>(k)];
        const uint32_t scale = scaleOf(chord);
        // Heights count steps of a seven-note scale; a pentatonic's steps are wider, so fewer of them.
        const int32_t size = std::max(std::popcount(scale), 1);
        const auto steps = static_cast<int32_t>(std::lround(static_cast<double>(h) * size / 7.0));
        int32_t pitch = steps == 0 ? anchor : stepAlong(anchor, steps, scale);
        const int32_t dir = h >= previous ? 1 : -1;
        if (strong) {
            pitch = nearestIn(pitch, tonesOf(chord), dir);
        } else if (!has(scale, pitch)) {
            pitch = nearestIn(pitch, scale, dir);
        }
        // Where the shape moves, the tune moves: a snap to the chord may not flatten it to one note.
        if (pitch == previousPitch && h != previous) pitch = nextIn(pitch, strong ? tonesOf(chord) : scale, dir);
        previous = h;
        previousPitch = pitch;
        // Worked out around the key's own centre, and only then folded into the register, so the
        // tune in another key is the same tune.
        headPitch_ = pitch;
        pitch = fold(pitch, lo_, hi_);

        const bool last = end >= shape.length;
        const double gate = last ? 0.9 : lengthUnits >= units_ ? 0.88 : idiom_ == Idiom::Jazz ? 0.96 : 0.86;
        const double length = std::min((unitBeat(unit + lengthUnits) - unitBeat(unit)) * gate, 8.0);
        float velocity = 0.5f + 0.08f * bar.busy + 0.004f * static_cast<float>(pitch - centre_);
        if (unit == 0) velocity += 0.03f;
        if (idiom_ == Idiom::Jazz && units_ == 2 && sub == 1) velocity += 0.04f;
        out[static_cast<size_t>(count++)] = {bar.start + unitBeat(unit) + late(bar), length, pitch, touch(velocity)};
        lastPitch_ = pitch;
    }
    return count;
}

// ---- The solos ---------------------------------------------------------------------------------

void BandLead::append(char c, int8_t step, int8_t record, bool arpeggio) noexcept {
    if (qCount_ >= kQueue) return;
    queue_[static_cast<size_t>((qHead_ + qCount_) % kQueue)] = {c, step, record, arpeggio};
    ++qCount_;
    qEnd_ = (qEnd_ + 1) % (beats_ * units_);
}

void BandLead::generatePhrase(float intensity, float tempo) noexcept {
    float rho = 0.18f + 0.62f * intensity;
    if (tempo > 170.0f) {
        rho *= 0.55f;
    } else if (tempo > 140.0f) {
        rho *= 0.75f;
    }
    // Short phrases and long rests when it is quiet; longer lines as it builds.
    static constexpr std::array<int32_t, 5> kLengths = {2, 3, 4, 6, 8};
    const std::array<float, 5> lengthWeights = {0.25f - 0.1f * intensity, 0.2f, 0.3f, 0.1f + 0.15f * intensity, 0.03f + 0.2f * intensity};
    const int32_t beats = kLengths[static_cast<size_t>(choose(lengthWeights, solo_.uniform()))];
    static constexpr std::array<int32_t, 4> kRests = {1, 2, 3, 4};
    const std::array<float, 4> restWeights = {0.15f + 0.3f * intensity, 0.4f, 0.25f - 0.1f * intensity, 0.2f - 0.15f * intensity};
    const int32_t rest = kRests[static_cast<size_t>(choose(restWeights, solo_.uniform()))];
    const bool arpeggio = solo_.uniform() < 0.18f;
    // Now and then the phrase answers the last one: its rhythm and its shape, from a new note.
    const bool replay = memoryValid_ && solo_.uniform() < 0.35f;
    const bool record = !replay && !recording_;

    std::array<char, 3> cell{};
    bool sounding = false;
    int32_t replayed = 0, recorded = 0;
    std::array<char, 2 * 3> rhythm{};
    for (int32_t b = 0; b < beats; ++b) {
        const bool fromMemory = replay && (b + 1) * units_ <= memoryUnits_;
        if (fromMemory) {
            for (int32_t i = 0; i < units_; ++i) cell[static_cast<size_t>(i)] = memoryRhythm_[static_cast<size_t>(b * units_ + i)];
            for (int32_t i = 0; i < units_; ++i) {
                if (cell[static_cast<size_t>(i)] == '.' && !sounding) cell[static_cast<size_t>(i)] = '_';
                if (cell[static_cast<size_t>(i)] == 'x') sounding = true;
                if (cell[static_cast<size_t>(i)] == '_') sounding = false;
            }
        } else {
            sounding = beatCell(cell.data(), solo_, rho, sigma_, sounding, qEnd_ == 0);
        }
        if (b == 0 && std::count(cell.begin(), cell.begin() + units_, 'x') == 0) {
            for (int32_t i = 0; i < units_; ++i) cell[static_cast<size_t>(i)] = i == units_ - 1 ? 'x' : '_';
            sounding = true;
        }
        if (b == beats - 1 && !sounding) {
            // A phrase ends on a note that is let ring, not on silence.
            for (int32_t i = 0; i < units_; ++i) cell[static_cast<size_t>(i)] = i == 0 ? 'x' : '.';
            sounding = true;
        }
        for (int32_t i = 0; i < units_; ++i) {
            const char c = cell[static_cast<size_t>(i)];
            int8_t step = kNoStep, mark = -1;
            if (c == 'x' && fromMemory && replayed < memoryNotes_) {
                step = replayed == 0 ? kFirstStep : memoryStep_[static_cast<size_t>(replayed)];
                ++replayed;
            }
            if (c == 'x' && record && b < 2 && recorded < static_cast<int32_t>(pendingStep_.size())) mark = static_cast<int8_t>(recorded++);
            if (record && b < 2) rhythm[static_cast<size_t>(b * units_ + i)] = c;
            append(c, step, mark, arpeggio);
        }
    }
    for (int32_t i = 0; i < rest * units_; ++i) append('_', kNoStep, -1, false);
    if (record && recorded >= 2) {
        recording_ = true;
        pendingRhythm_ = rhythm;
        pendingUnits_ = std::min(beats, 2) * units_;
        pendingNotes_ = recorded;
    } else if (record && recorded > 0) {
        // Too short to answer: forget the marks.
        for (int32_t i = 0; i < qCount_; ++i) queue_[static_cast<size_t>((qHead_ + i) % kQueue)].record = -1;
    }
}

int32_t BandLead::planSolo(const LeadBar& bar, const BandChart& chart, std::span<LeadNote> out) noexcept {
    const int32_t perBar = beats_ * units_;
    if (last_ != LeadSection::Solo) {
        // A new stretch of solos: from where the tune left off, after a breath.
        qHead_ = qCount_ = qEnd_ = 0;
        target_ = -1;
        recording_ = false;
        pitch_ = lastPitch_;
        dir_ = pitch_ > centre_ ? -1 : 1;
        if (solo_.uniform() < 0.6f) {
            for (int32_t i = 0; i < units_; ++i) append('_', kNoStep, -1, false);
        }
    }
    const int32_t bars = std::max(chart.bars, 1);
    const float through = static_cast<float>(((bar.chartBar % bars) + bars) % bars) / static_cast<float>(bars);
    float intensity = 0.2f + 0.45f * bar.busy + std::min(0.24f, 0.08f * static_cast<float>(bar.soloChorus)) + 0.1f * through;
    intensity = std::clamp(intensity, 0.0f, 0.35f + 0.6f * bar.busy);
    for (int32_t guard = 0; qCount_ < 3 * perBar && guard < 16; ++guard) generatePhrase(intensity, bar.tempo);

    int32_t count = 0;
    const int32_t available = std::min(qCount_, kQueue);
    for (int32_t unit = 0; unit < perBar && unit < available && count < static_cast<int32_t>(out.size()); ++unit) {
        const Unit& u = peek(unit);
        if (u.c != 'x') continue;
        int32_t end = unit + 1;
        while (end < available && peek(end).c == '.') ++end;
        int32_t after = end;
        while (after < available && peek(after).c == '_') ++after;
        const bool phraseEnd = after - end >= units_ || after >= available;
        const int32_t nextOnset = !phraseEnd && after < available ? after : -1;
        const int32_t lengthUnits = end - unit;

        const BandChord chord = chordIn(bar, chart, unit);
        const bool changedHere = unit > 0 && !(chord == chordIn(bar, chart, unit - 1));
        const int32_t sub = unit % units_, beat = unit / units_;
        const bool strong = (sub == 0 && (beat == 0 || 2 * beat == beats_)) || lengthUnits >= units_ || changedHere || phraseEnd;
        const uint32_t scale = scaleOf(chord), tones = tonesOf(chord);

        int32_t p = pitch_;
        if (target_ >= 0) {
            p = target_;  // where the approach was heading
            target_ = -1;
        } else if (u.step == kFirstStep) {
            p = nearestIn(pitch_ + static_cast<int32_t>(solo_.below(9)) - 4, tones, dir_);
        } else if (u.step != kNoStep) {
            p = nearestIn(pitch_ + u.step, strong ? tones : scale, u.step >= 0 ? 1 : -1);
        } else if (nextOnset >= 0 && nextOnset - unit <= units_ && chromatic_ > 0.0f &&
                   !(chordIn(bar, chart, nextOnset) == chord) && solo_.uniform() < chromatic_) {
            // A half step into the next chord's third or seventh, from the side the line comes from.
            const BandChord next = chordIn(bar, chart, nextOnset);
            const ChordTones t = chordTones(next.kind);
            const uint32_t guide = rotateClasses(bits({t.third, t.seventh}), next.root);
            const int32_t goal = fold(nearestIn(pitch_ + 2 * dir_, guide, dir_), lo_ + 1, hi_ - 1);
            p = goal - (goal >= pitch_ ? 1 : -1);
            target_ = goal;
        } else if (strong) {
            p = nextIn(pitch_, tones, dir_);
            if (std::abs(p - pitch_) > 5) p = nearestIn(pitch_, tones, dir_);
        } else if (u.arpeggio) {
            p = nextIn(pitch_, tones, dir_);
        } else {
            p = nextIn(pitch_, scale, dir_);
            if (solo_.uniform() < 0.15f) p = nextIn(p, scale, dir_);
        }
        if (phraseEnd && target_ < 0 && !has(tones, p)) p = nearestIn(p, tones, -1);
        p = fold(p, lo_, hi_);
        if (target_ >= 0 && std::abs(target_ - p) != 1) target_ = -1;  // folded away from its goal

        if (p >= hi_ - 3) {
            dir_ = -1;
        } else if (p <= lo_ + 3) {
            dir_ = 1;
        } else if (std::abs(p - pitch_) >= 5) {
            dir_ = p > pitch_ ? -1 : 1;  // a leap is answered by a step back
        } else if (solo_.uniform() < 0.14f) {
            dir_ = -dir_;
        }

        if (u.record >= 0 && recording_) {
            const auto index = static_cast<size_t>(u.record);
            if (index < pendingStep_.size()) pendingStep_[index] = static_cast<int8_t>(std::clamp(p - pitch_, -24, 24));
            if (u.record == pendingNotes_ - 1) {
                memoryRhythm_ = pendingRhythm_;
                memoryStep_ = pendingStep_;
                memoryUnits_ = pendingUnits_;
                memoryNotes_ = pendingNotes_;
                memoryValid_ = true;
                recording_ = false;
            }
        }
        pitch_ = p;
        lastPitch_ = p;

        const double gate = phraseEnd ? 0.9 : lengthUnits >= units_ ? 0.88
                            : idiom_ == Idiom::Jazz || idiom_ == Idiom::Blues ? 0.95 : 0.82;
        const double length = std::min((unitBeat(unit + lengthUnits) - unitBeat(unit)) * gate, 6.0);
        float velocity = 0.42f + 0.2f * intensity + 0.005f * static_cast<float>(p - centre_);
        if (idiom_ == Idiom::Jazz && units_ == 2 && sub == 1) velocity += 0.05f;
        if (phraseEnd) velocity -= 0.03f;
        out[static_cast<size_t>(count++)] = {bar.start + unitBeat(unit) + late(bar), length, p, touch(velocity)};
    }
    const int32_t used = std::min(perBar, qCount_);
    qHead_ = (qHead_ + used) % kQueue;
    qCount_ -= used;
    return count;
}

// ---- The bar -----------------------------------------------------------------------------------

int32_t BandLead::planBar(const LeadBar& bar, const BandStyle& style, const BandChart& chart, std::span<LeadNote> out) noexcept {
    setGrid(style, bar.swing);
    home_ = chart.count > 0 ? chart.slots[0].chord.root : 0;
    int32_t count = 0;
    if (chart.count > 0) {
        if (bar.section == LeadSection::Head) {
            count = planHead(bar, chart, out);
        } else if (bar.section == LeadSection::Solo) {
            count = planSolo(bar, chart, out);
        }
    }
    last_ = bar.section;
    return count;
}

int32_t BandLead::finish(const BandChord& home, double at, double length, std::span<LeadNote> out) noexcept {
    if (out.empty()) return 0;
    // Home's root, third or fifth, whichever is nearest the last note, settling downwards.
    const ChordTones t = chordTones(home.kind);
    const uint32_t mask = rotateClasses(bits({0, t.third, t.fifth}), home.root);
    const int32_t p = fold(nearestIn(lastPitch_, mask, -1), lo_, hi_);
    out[0] = {at, length, p, touch(0.5f)};
    lastPitch_ = p;
    return 1;
}

int32_t BandLead::shell(const BandChord& chord, const BandStyle& style, std::array<int32_t, 3>& notes) noexcept {
    setGrid(style, style.swing);
    const ChordTones t = chordTones(chord.kind);
    std::array<int32_t, 3> steps{};
    int32_t count = 0;
    if (idiom_ == Idiom::Plain) {
        steps = {0, t.third, t.fifth};
        count = 3;
    } else {
        steps = {t.third, t.seventh, 0};
        count = 2;
    }
    // Each note into B flat 2 .. B 3: low enough to stay out of the right hand's way, high enough
    // not to growl. Folding each keeps the hand within an octave and a bit.
    int32_t sum = 0;
    for (int32_t i = 0; i < count; ++i) {
        notes[static_cast<size_t>(i)] = fold(48 + classOf(chord.root + steps[static_cast<size_t>(i)]), 46, 59);
        sum += notes[static_cast<size_t>(i)];
    }
    std::sort(notes.begin(), notes.begin() + count);
    shellCentre_ = sum / std::max(count, 1);
    return count;
}

}  // namespace hk

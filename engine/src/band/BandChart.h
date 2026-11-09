/**
 * @file BandChart.h
 * @brief Chord symbols and the chart a backing band plays from.
 *
 * A chart is what a player would be handed on a gig: "Dm7 G7 | Cmaj7 | Cmaj7". Bars are split by
 * `|`, and the chords of a bar share it evenly, so "C G7" is two beats each in 4/4. A `.` holds the
 * chord before it for a slot ("C . . G7" is three beats and one), and `%` repeats the bar before.
 * An empty bar between chords holds the chord before it ("Am | | G"); a bar line before the first
 * chord or after the last only opens or closes the chart. With no bar lines at all, each chord
 * takes a bar.
 *
 * Parsing and naming run on the control thread. The result is a plain value with fixed storage, so
 * the audio thread can read it without allocating.
 */
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>

namespace hk {

enum class ChordKind : int32_t {
    Major, Minor, Dom7, Maj7, Min7, Maj6, Min6, HalfDim, Dim7, Sus4, Dom7Sus4, Aug, MinMaj7,
    Dom9, Dom13, Dom7b9, Dom7s9, Maj9, Min9,
    Count
};

/** One chord: pitch classes 0 (C) to 11 (B). `bass` differs from `root` in a slash chord. */
struct BandChord {
    int32_t root = 0;
    int32_t bass = 0;
    ChordKind kind = ChordKind::Major;

    bool operator==(const BandChord&) const = default;
};

/** The notes a bass player reaches for, in semitones above the root. */
struct ChordTones {
    int32_t third = 4, fifth = 7, seventh = 10;
};
ChordTones chordTones(ChordKind kind) noexcept;

/** The scale a walking line moves through, as a bit per semitone above the root. */
uint32_t chordScale(ChordKind kind) noexcept;

/** A chord's own notes, as a bit per pitch class from C, with the bass of a slash chord. */
uint32_t chordClasses(const BandChord& chord) noexcept;

/** Rotates a mask of semitones above a root into a mask of pitch classes from C. */
uint32_t rotateClasses(uint32_t steps, int32_t root) noexcept;

/** Reads the kind of chord in a set of pitch classes (one bit each), given its root. */
ChordKind chordKindOf(uint32_t classes, int32_t root) noexcept;

struct BandChart {
    static constexpr int32_t kMaxSlots = 256;

    struct Slot {
        BandChord chord;
        int32_t bar = 0;
        float position = 0.0f;       ///< How far through the bar it starts, 0..1.
        std::array<char, 16> name{};  ///< As printed, in the transposed key.
    };

    std::array<Slot, kMaxSlots> slots{};
    int32_t count = 0;
    int32_t bars = 0;
};

/** Reads one chord symbol, moved up by `transpose` semitones. False if it is not a chord. */
bool parseChord(std::string_view symbol, int32_t transpose, BandChord& chord, std::string* name = nullptr);

/** Reads a chart, moved up by `transpose` semitones. False if any chord cannot be read. */
bool parseChart(std::string_view text, int32_t transpose, BandChart& chart);

/** The chart as text, in its transposed key. Parsing this gives the same chart back. */
std::string chartText(const BandChart& chart);

}  // namespace hk

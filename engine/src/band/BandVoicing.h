/**
 * @file BandVoicing.h
 * @brief Chord shapes a guitarist's left hand can actually make.
 *
 * Stacking chord tones gives voicings no guitar plays. These are grips: real shapes, fretted from
 * a root on the low E or A string and moved up the neck, as a player moves a barre. The Open family
 * uses the first-position shapes where a key has one, because open strings are most of what makes
 * a folk or Spanish guitar ring. Jazz uses four-note grips with colour, and Shell keeps only the
 * lowest three strings of those, the root, third and seventh of a big-band rhythm player.
 *
 * The app's fretboard ports these tables (app/Sources/Fretboard/BandGrips.swift) so it shows the
 * shapes the band plays: change both together.
 */
#pragma once

#include <array>
#include <cstdint>

#include "band/BandChart.h"

namespace hk {

enum class GripFamily : int32_t { Open, Barre, Jazz, Shell };

/** A chord under the hand. Notes run from the low E string to the high E. */
struct GuitarVoicing {
    static constexpr int32_t kStrings = 6;

    std::array<int32_t, kStrings> notes{-1, -1, -1, -1, -1, -1};  ///< MIDI, or -1 for a string not played.
    int32_t bassString = 0;  ///< Where the root is.
    int32_t altBass = -1;    ///< The note a thumb alternates to, a fifth from the root.
    int32_t fret = 0;        ///< Where the hand is.

    /** Lowest sounding string at or above `string`, or the highest sounding string. */
    int32_t soundingString(int32_t string) const noexcept;
    /** How many strings sound. */
    int32_t count() const noexcept;
};

/** The shape of `chord` closest to `handFret`, so a hand does not jump between chords. */
GuitarVoicing voiceChord(const BandChord& chord, GripFamily family, int32_t handFret) noexcept;

}  // namespace hk

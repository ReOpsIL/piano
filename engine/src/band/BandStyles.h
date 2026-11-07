/**
 * @file BandStyles.h
 * @brief What a backing band can play: styles, and the progressions that go with them.
 *
 * A style is how a player's right hand moves, written the way a player would count it. Each bar is
 * a string with one character per step, and a `|` chains bars into a phrase.
 *
 *   Guitar:
 *     D d   strum down, loud or soft (every string)     U u   strum up (the top strings)
 *     C c   chord played as one, with the fingers       X x   chop: a strum damped at once
 *     T     thumb on the root      A   thumb on the alternate bass, a fifth from the root
 *     P     pinch: thumb and top string together        1-6   one string, 1 being the high E
 *     e f g the root with a fifth, sixth or flat seventh: the left hand of a boogie
 *     .     nothing: what is ringing goes on ringing
 *
 *   Bass:
 *     R root      F fifth above     L fifth below     O octave     3 5 6 7 chord tones
 *     a a semitone under the next chord's root        . nothing
 *
 * Patterns run from sparse to busy, and the Busy control leans on one end or the other. Tables are
 * static data, read on the audio thread without any allocation.
 */
#pragma once

#include <cstdint>
#include <span>

#include "band/BandVoicing.h"

namespace hk {

enum class BassLine : int32_t {
    None,     ///< The guitar's thumb is the bass.
    Walking,  ///< A new line each time, from the chords.
    Pattern,  ///< One of the style's bass patterns.
};

struct BandStyle {
    const char* name;
    const char* family;
    const char* description;
    float tempo;            ///< Beats per minute it sits best at.
    int32_t beatsPerBar;
    int32_t stepsPerBeat;   ///< 2 eighths, 3 triplets, 4 sixteenths.
    float swing;            ///< Where the off-beat falls: 0.5 straight, 0.67 a full triplet swing.
    GripFamily grips;
    float strumMs;          ///< Between strings.
    float gateBeats;        ///< How long chords sound, or 0 to let them ring until the next.
    std::span<const char* const> comp;
    BassLine bass;
    std::span<const char* const> bassPatterns;
    const char* guitarPreset;
    const char* bassPreset;
    const char* progression;  ///< The chart it is usually heard with.
};

struct BandProgression {
    const char* name;
    const char* family;
    const char* chart;  ///< In C or A minor. The Key control moves it.
};

std::span<const BandStyle> bandStyles() noexcept;
std::span<const BandProgression> bandProgressions() noexcept;

}  // namespace hk

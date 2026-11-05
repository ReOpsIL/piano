/**
 * @file Temperament.cpp
 * @brief Temperament tables.
 */
#include "model/Temperament.h"

#include <algorithm>

namespace hk {
namespace {

/** Cents from equal temperament for C, C#, D, Eb, E, F, F#, G, G#, A, Bb, B, tuned on C. */
using Table = std::array<double, 12>;
constexpr std::array<Table, kNumTemperaments> kTables = {{
    // Equal.
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    // Pythagorean: eleven pure fifths from Eb to G#, the wolf between G# and Eb.
    {0, 13.7, 3.9, -5.9, 7.8, -2.0, 11.7, 2.0, 15.6, 5.9, -3.9, 9.8},
    // Quarter-comma meantone: pure major thirds, fifths narrowed by 5.4 cents.
    {0, -24.1, -6.8, 10.3, -13.7, 3.4, -20.5, -3.4, -27.4, -10.3, 6.8, -17.1},
    // Werckmeister III: four fifths narrowed by a quarter of the Pythagorean comma.
    {0, -9.8, -7.8, -5.9, -9.8, -2.0, -11.7, -3.9, -7.8, -11.7, -3.9, -7.8},
    // Kirnberger III: a pure C-E, with the comma spread over four fifths.
    {0, -9.8, -6.8, -5.9, -13.7, -2.0, -9.8, -3.4, -7.8, -10.3, -3.9, -11.7},
    // Vallotti: six fifths narrowed by a sixth of the comma, six pure.
    {0, -5.9, -3.9, -2.0, -7.8, 2.0, -7.8, -2.0, -3.9, -5.9, 0.0, -9.8},
    // Five-limit just intonation on C: pure thirds and fifths around the tonic.
    {0, 11.7, 3.9, 15.6, -13.7, -2.0, -9.8, 2.0, 13.7, -15.6, 17.6, -11.7},
}};

constexpr int32_t kPitchClassA = 9;

constexpr int32_t wrap(int32_t value) noexcept { return ((value % 12) + 12) % 12; }

}  // namespace

double temperamentCents(int32_t temperament, int32_t key, int32_t midi) noexcept {
    const Table& table = kTables[static_cast<size_t>(std::clamp(temperament, 0, kNumTemperaments - 1))];
    const auto offset = [&](int32_t pitchClass) { return table[static_cast<size_t>(wrap(pitchClass - key))]; };
    return offset(midi) - offset(kPitchClassA);
}

}  // namespace hk

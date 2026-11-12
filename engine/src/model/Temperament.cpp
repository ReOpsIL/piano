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
    // Maqam Rast in quarter tones (24 to the octave): the third and the seventh half-flat.
    {0, 0, 0, 0, -50, 0, 0, 0, 0, 0, 0, -50},
    // Maqam Bayati, and Saba, on their home: the second half-flat, 150 cents up.
    {0, 0, -50, 0, 0, 0, 0, 0, 0, 0, 0, 0},
    // Maqam Sikah, on its home (itself a half-flat note): 150, 350, 550, 850 and 1050 cents up.
    {0, 0, -50, 0, -50, 0, -50, 0, 0, -50, 0, -50},
    // A raga's intonation over the drone: the shuddha notes just (Re 204, Ga 386, Dha 884, Ni 1088),
    // the komal notes low as Hindustani musicians sing them (re 90, ga 294, dha 792, ni 996).
    {0, -9.8, 3.9, -5.9, -13.7, -2.0, -9.8, 2.0, -7.8, -15.6, -3.9, -11.7},
    // Slendro: five nearly equal steps of about 240 cents, on C, D, F, G and A.
    {0, 0, 40, 0, 0, -20, 0, 20, 0, 60, 0, 0},
    // Pelog: seven unequal steps, as one Javanese set measures (0, 120, 270, 540, 670, 785, 950),
    // on C, D flat, E flat, F, G, A flat and A. Every gamelan is tuned a little differently.
    {0, 20, 0, -30, 0, 40, 0, -30, -15, 50, 0, 0},
}};

constexpr int32_t kPitchClassA = 9;

constexpr int32_t wrap(int32_t value) noexcept { return ((value % 12) + 12) % 12; }

}  // namespace

double temperamentCents(int32_t temperament, int32_t key, int32_t midi) noexcept {
    const Table& table = kTables[static_cast<size_t>(std::clamp(temperament, 0, kNumTemperaments - 1))];
    const auto offset = [&](int32_t pitchClass) { return table[static_cast<size_t>(wrap(pitchClass - key))]; };
    return offset(midi) - offset(kPitchClassA);
}

double temperamentStepCents(int32_t temperament, int32_t step) noexcept {
    const Table& table = kTables[static_cast<size_t>(std::clamp(temperament, 0, kNumTemperaments - 1))];
    return 100.0 * wrap(step) + table[static_cast<size_t>(wrap(step))] - table[0];
}

}  // namespace hk

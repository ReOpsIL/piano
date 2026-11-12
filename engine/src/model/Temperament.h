/**
 * @file Temperament.h
 * @brief Historical keyboard temperaments as cents offsets from equal temperament.
 *
 * A temperament decides where the comma goes. The twelve fifths of a keyboard cannot all be pure,
 * so older tunings keep some keys very sweet and let others suffer: meantone has pure major thirds
 * in the common keys and a howling "wolf" fifth in the remote ones, while the well temperaments
 * (Werckmeister, Kirnberger, Vallotti) make every key usable but give each its own colour.
 *
 * Offsets are given for a tuning on C and rotated by the chosen key. They are then shifted so A
 * stays where the A4 control puts it, as a tuner would.
 *
 * After the historical ones come the tunings of other traditions, each on its home note (the key):
 * Arabic maqamat in quarter tones (Rast, Bayati, Sikah), the just intonation of a raga with its low
 * komal notes, and the two gamelan scales, slendro and pelog. A scale uses at most one tuning of each
 * pitch class, so twelve offsets carry it: Rast's B half-flat and the B flat it turns into coming
 * down are two pitch classes, each tuned its own way.
 */
#pragma once

#include <array>
#include <cstdint>

namespace hk {

/** Number of temperaments; matches the labels of the "temperament" parameter. */
inline constexpr int32_t kNumTemperaments = 13;

/** The tunings of other traditions, by index. */
inline constexpr int32_t kTemperamentRast = 7, kTemperamentBayati = 8, kTemperamentSikah = 9,
                         kTemperamentRaga = 10, kTemperamentSlendro = 11, kTemperamentPelog = 12;

/**
 * Offset from equal temperament in cents for `midi`.
 * @param temperament  Index into the table; 0 is equal temperament (always 0).
 * @param key          Pitch class the temperament is centred on, 0 = C.
 */
double temperamentCents(int32_t temperament, int32_t key, int32_t midi) noexcept;

/**
 * Where a step sits above the temperament's home in cents, as tuned: 100 for each semitone plus the
 * table's offset (Rast's third, 4 semitones, is 350). For showing a scale at its true pitch.
 */
double temperamentStepCents(int32_t temperament, int32_t step) noexcept;

}  // namespace hk

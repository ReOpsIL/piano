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
 */
#pragma once

#include <array>
#include <cstdint>

namespace hk {

/** Number of temperaments; matches the labels of the "temperament" parameter. */
inline constexpr int32_t kNumTemperaments = 7;

/**
 * Offset from equal temperament in cents for `midi`.
 * @param temperament  Index into the table; 0 is equal temperament (always 0).
 * @param key          Pitch class the temperament is centred on, 0 = C.
 */
double temperamentCents(int32_t temperament, int32_t key, int32_t midi) noexcept;

}  // namespace hk

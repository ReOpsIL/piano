/**
 * @file KeyVoicing.h
 * @brief Per-key voicing of an acoustic piano: what a piano technician adjusts key by key.
 *
 * The knobs of a patch scale the calibration curves of the whole instrument (CalibrationData.h).
 * A voicer works the other way round: they play one note, find it too bright, too short or a
 * little flat, and fix that hammer, that unison, that string, blending the change into the
 * neighbours so no key stands out. KeyVoicing holds those adjustments: for each quantity, one
 * amount per key, -1 ... 1, where 0 leaves the key exactly as the patch makes it.
 *
 * The amounts are relative to the patch: a key's hardness is the Hardness knob plus its voicing,
 * its sustain the Sustain knob times its voicing. They are applied where the model is built
 * (designKey, buildKeyModel), never on the audio thread, and an all-zero voicing changes nothing
 * at all: every factor is then exactly 1 (or every offset exactly 0), so a patch without voicing
 * renders bit for bit as before.
 */
#pragma once

#include <array>
#include <cstdint>

namespace hk {

/** The quantities a key can be voiced by. Order is the C API's (append only). */
enum class VoicingId : int32_t {
    Level,          ///< Loudness of the key, dB.
    Brightness,     ///< Spectral tilt of the partials, dB per octave above the fundamental.
    Hardness,       ///< Felt stiffness, in Hardness-knob units added to the knob.
    Hardening,      ///< Felt non-linearity, in Hardening-knob units added to the knob.
    HammerMass,     ///< Hammer mass, multiplier.
    StrikePoint,    ///< Strike position along the string, multiplier.
    FeltWear,       ///< Unevenness of the hammer across the unison, added to the Felt Wear knob.
    Tuning,         ///< Pitch, cents.
    UnisonWidth,    ///< Mistuning within the unison, cents added to the Unison Width knob.
    Inharmonicity,  ///< String stiffness B, multiplier.
    Sustain,        ///< Divides the string's own losses, multiplier.
    HfDamping,      ///< Frequency-dependent string loss, multiplier.
    Coupling,       ///< Energy taken by the bridge (prompt sound vs. aftersound), multiplier.
    Aftersound,     ///< Level of the sideways (horizontal) vibration, multiplier.
    Phantom,        ///< Phantom partials (longitudinal coupling), multiplier.
    Dampers,        ///< How hard the damper stops the key, multiplier.
    Count
};

inline constexpr int32_t kVoicingCount = static_cast<int32_t>(VoicingId::Count);
inline constexpr int32_t kVoicingKeys = 88;

/** Description of one voicing quantity: its value at amounts -1, 0 and 1. */
struct VoicingSpec {
    const char* id;
    const char* name;
    const char* group;
    const char* unit;
    const char* description;
    float low;      ///< Value at amount -1.
    float neutral;  ///< Value at amount 0 (leaves the key as the patch makes it).
    float high;     ///< Value at amount +1.
    bool log;       ///< Geometric between the points (multipliers), else linear.
};

/** The table of quantities, in VoicingId order. */
const std::array<VoicingSpec, kVoicingCount>& voicingTable() noexcept;

/**
 * The value an amount stands for: `neutral` at 0, `low` at -1, `high` at 1, geometric for
 * multipliers and linear otherwise. Exactly `neutral` at 0.
 */
double voicingValue(VoicingId id, float amount) noexcept;

/** Amounts of every quantity for every key (0 = as the patch makes it). */
struct KeyVoicing {
    std::array<std::array<float, kVoicingKeys>, kVoicingCount> amount{};

    float get(VoicingId id, int32_t key) const noexcept {
        return amount[static_cast<size_t>(id)][static_cast<size_t>(key)];
    }
    /** The quantity's value at a key (see voicingValue). */
    double value(VoicingId id, int32_t key) const noexcept { return voicingValue(id, get(id, key)); }
    /** True when no key is voiced: the model is then built exactly as without a voicing. */
    bool neutral() const noexcept;
};

}  // namespace hk

/**
 * @file KeyDesign.h
 * @brief Physical description ("scale design") of one key of the piano.
 *
 * A piano maker's scale design specifies, for every key, the speaking length,
 * tension, wire and the hammer. KeyDesign holds those quantities in SI units;
 * `designKey()` derives them from smooth curves fitted to concert-grand data
 * (and refined against reference recordings, see CalibrationData.h),
 * combined with the user's tuning/inharmonicity/strike-point parameters.
 *
 * Everything downstream (modal string model, hammer interaction, dampers) is
 * computed from these numbers, so this file is where the "instrument" lives.
 */
#pragma once

#include "model/CalibrationData.h"
#include "model/KeyVoicing.h"

#include <cstdint>

namespace hk {

/** Physical data of the felt hammer of one key. */
struct HammerDesign {
    double massKg = 0.0085;    ///< Effective hammer mass (head + shank share).
    double stiffness = 1e9;    ///< Felt stiffness K in F = K * compression^p  [N / m^p].
    double exponent = 2.5;     ///< Felt non-linearity exponent p.
    double hysteresis = 0.15;  ///< Hunt-Crossley damping alpha [s/m]: F *= (1 + alpha * dCompression/dt).
    double contactTimeMs = 2;  ///< Target contact duration at the reference velocity (for K fitting).
    /// The key's voicing, applied after the felt is fitted, the way the Hardness, Hardening and Mass
    /// knobs are at each strike (exactly 1, 0 and 1 for a key that is not voiced).
    double stiffnessTrim = 1.0;  ///< Multiplies K.
    double exponentTrim = 0.0;   ///< Added to p (K rescaled to keep the force at mf).
    double massTrim = 1.0;       ///< Multiplies the mass.
    /// Multiplies the share of the string's wave that returns to the hammer from the agraffe and
    /// bridge during contact (the Wave Return calibration).
    double reflectionScale = 1.0;
};

/** Complete physical design of one key (all strings of the unison share it). */
struct KeyDesign {
    int32_t midi = 60;
    int32_t index = 39;          ///< 0 = A0 ... 87 = C8.
    double targetHz = 261.63;    ///< Tuned pitch of partial 1 (includes stretch tuning).
    double f0 = 261.6;           ///< Fundamental of the ideal (flexible) string: targetHz / sqrt(1 + B).
    int32_t stringCount = 3;     ///< 1 (low bass), 2 (bass), 3 (rest).
    double lengthM = 0.62;       ///< Speaking length L.
    double tensionN = 750;       ///< Tension T per string.
    double densityKgM = 0.007;   ///< Linear mass density mu, from T and f0.
    double impedance = 2.3;      ///< Characteristic impedance Z = sqrt(T mu) [kg/s].
    double inharmonicity = 4e-4; ///< Stiffness coefficient B: f_n = n f0 sqrt(1 + B n^2).
    double strikeRatio = 0.12;   ///< Hammer position / speaking length.
    bool hasDamper = true;       ///< Top ~1.5 octaves have no dampers.
    double pan = 0.0;            ///< Stereo position of the strings, -1 (bass, left) ... 1 (treble).
    double lengthScale = 1.0;    ///< Speaking length relative to the concert-grand design (instrument size).
    HammerDesign hammer{};
};

/** User parameters that influence the scale design (subset of the parameter store). */
struct DesignParams {
    double a4Hz = 440.0;
    double stretch = 1.0;        ///< Multiplier for the stretch-tuning curve.
    double inharmonicity = 1.0;  ///< Multiplier for B.
    double strikePoint = 1.0;    ///< Multiplier for the strike ratio.
    double sizeM = 2.74;         ///< Instrument length; shortens the bass and mid strings of smaller pianos.
    double stringLength = 1.0;   ///< Bass and mid speaking length on top of the instrument's own.
    int32_t temperament = 0;     ///< See Temperament.h; 0 is equal.
    int32_t temperamentKey = 0;  ///< Pitch class the temperament is centred on.
    int32_t singleStringsTop = calib::kLastMonochord;  ///< Highest MIDI note with 1 string.
    int32_t doubleStringsTop = calib::kLastBichord;    ///< Highest MIDI note with 2 strings.
    double tension = 1.0;       ///< Multiplies every string's tension (calibration).
    double feltDamping = 1.0;   ///< Multiplies the felt's hysteresis (calibration).
    double waveReturn = 1.0;    ///< Multiplies the wave returning to the hammer (calibration).
    /// Per-key voicing, or null for none (then nothing differs from an unvoiced build). Not owned:
    /// it must outlive the build that reads it.
    const KeyVoicing* voicing = nullptr;
};

/** Builds the physical design of key `index` (0..87). Pure function, thread-safe. */
KeyDesign designKey(int32_t index, const DesignParams& params);

/** Stretch-tuning offset in cents for a MIDI note at stretch = 1 (calibrated Railsback curve). */
double stretchCents(double midi) noexcept;

}  // namespace hk

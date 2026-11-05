/**
 * @file CalibrationData.h
 * @brief Breakpoint curves (indexed by MIDI note) that define the default instrument.
 *
 * These are the knobs a "piano voicer" would turn. Initial values come from
 * the acoustics literature on concert grands (Conklin; Askenfelt & Jansson;
 * Chaigne & Askenfelt; Bank & Valimaki; Fletcher & Rossing) and are then
 * refined by comparing rendered notes against reference recordings with the
 * tools in tools/analysis (see docs/CALIBRATION.md). Keep every curve smooth:
 * the analysis fits trends, not individual notes.
 *
 * All tables are linearly interpolated between breakpoints and clamped at the
 * ends (see interpolateTable in MathUtil.h).
 */
#pragma once

namespace hk::calib {

// ---- String scaling ------------------------------------------------------------------------

/** MIDI breakpoints for the inharmonicity curve. */
inline constexpr double kInharmonicityMidi[] = {21, 33, 40, 48, 60, 72, 84, 96, 108};
/** log10(B) at those breakpoints: minimum near the bass break, rising steeply in the treble. */
inline constexpr double kInharmonicityLog10[] = {-3.55, -3.95, -4.05, -3.80, -3.42, -3.00, -2.55, -2.10, -1.65};

/** Speaking length: ideal 1.885x per octave in the treble, foreshortened in the bass (metres). */
inline constexpr double kTrebleLengthC8 = 0.052;
inline constexpr double kLengthRatioPerOctave = 1.885;
inline constexpr double kLengthBreakMidi = 48;     ///< Below this the bass is foreshortened.
inline constexpr double kLengthA0 = 1.98;

/** Tension per string (N). */
inline constexpr double kTensionMidi[] = {21, 40, 90, 108};
inline constexpr double kTensionN[] = {1300, 760, 740, 650};

/** Highest MIDI note with 1 string, highest with 2 strings (rest have 3). */
inline constexpr int kLastMonochord = 28;  // E1
inline constexpr int kLastBichord = 41;    // F2

/** Lowest MIDI note without a damper. */
inline constexpr int kFirstUndampedKey = 90;  // F#6

// ---- Hammer ---------------------------------------------------------------------------------

inline constexpr double kHammerMidi[] = {21, 40, 60, 84, 108};
inline constexpr double kHammerMassG[] = {11.0, 9.8, 8.6, 7.2, 5.8};
inline constexpr double kHammerExponent[] = {2.2, 2.4, 2.6, 2.9, 3.3};

/** Target hammer-string contact time at the reference hammer speed (ms), hardness 0.5. */
inline constexpr double kContactMidi[] = {21, 36, 48, 60, 72, 84, 96, 108};
inline constexpr double kContactMs[] = {4.2, 3.4, 2.7, 2.0, 1.4, 0.95, 0.65, 0.45};
inline constexpr double kContactReferenceSpeed = 2.0;  ///< m/s (mezzo-forte).

/** Strike position as a fraction of the speaking length. */
inline constexpr double kStrikeMidi[] = {21, 64, 84, 96, 108};
inline constexpr double kStrikeRatio[] = {0.125, 0.12, 0.095, 0.075, 0.06};

/** Hammer speed range mapped from MIDI velocity (m/s). */
inline constexpr double kHammerSpeedMin = 0.35;
inline constexpr double kHammerSpeedMax = 6.0;

// ---- Losses and bridge coupling -------------------------------------------------------------

/** Frequency-independent string loss b1 (1/s) and frequency-squared loss b3 (s) per key. */
inline constexpr double kLossMidi[] = {21, 48, 60, 84, 108};
inline constexpr double kLossB1[] = {0.35, 0.30, 0.30, 0.38, 0.55};
inline constexpr double kLossB3[] = {1.2e-6, 7.0e-7, 5.0e-7, 3.8e-7, 3.0e-7};

/**
 * Real part of the bridge/soundboard driving-point admittance (s/kg) at mid frequencies.
 * With string impedance Z and fundamental f0 a single string loses energy to the bridge at
 * the rate sigma = 2 f0 Z Re(Y) (amplitude, 1/s).
 */
inline constexpr double kBridgeAdmittance = 4.0e-4;
/** Admittance roll-off frequency above which the board becomes stiffer/heavier (Hz). */
inline constexpr double kAdmittanceRolloffHz = 2500.0;
/** Relative random spread of the admittance between partials (soundboard modal irregularity). */
inline constexpr double kAdmittanceSpread = 0.35;
/** Imaginary/real ratio of the bridge admittance (frequency pulling between unison strings). */
inline constexpr double kAdmittanceReactance = 0.3;

/** Damper: decay rate added to a partial of frequency f is kDamperRate * f / (f + kDamperCornerHz). */
inline constexpr double kDamperRate = 40.0;
inline constexpr double kDamperCornerHz = 80.0;

// ---- Output balance -------------------------------------------------------------------------

/** Per-key level trim (dB) from loudness matching against references. */
inline constexpr double kGainTrimMidi[] = {21, 108};
inline constexpr double kGainTrimDb[] = {0.0, 0.0};

/** Global scaling from bridge force (N) to output units. */
inline constexpr double kOutputScale = 2.5e-3;

}  // namespace hk::calib

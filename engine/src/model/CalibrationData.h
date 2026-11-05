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

/**
 * Stretch tuning (cents of partial 1 vs. equal temperament) at stretch = 1. Fitted to the
 * tuning of the reference pianos (concert tunings are stretched more in the treble than in
 * the bass, where the wound strings are less inharmonic).
 */
inline constexpr double kStretchMidi[] = {21, 24, 30, 36, 45, 57, 69, 72, 84, 96, 108};
inline constexpr double kStretchCents[] = {-19, -15, -6, -4, -1, 0, 0, 2.5, 8.5, 21, 42};

/** Highest MIDI note with 1 string, highest with 2 strings (rest have 3). */
inline constexpr int kLastMonochord = 28;  // E1
inline constexpr int kLastBichord = 41;    // F2

/** Lowest MIDI note without a damper. */
inline constexpr int kFirstUndampedKey = 90;  // F#6

// ---- Hammer ---------------------------------------------------------------------------------

inline constexpr double kHammerMidi[] = {21, 40, 60, 84, 108};
inline constexpr double kHammerMassG[] = {11.0, 9.8, 8.6, 7.2, 5.8};
inline constexpr double kHammerExponent[] = {2.2, 2.4, 2.6, 2.7, 2.85};

/**
 * Target hammer-string contact time at the reference hammer speed (ms), hardness 0.5.
 * Treble values were lengthened after comparing attack spectral tilt with the references
 * (the real treble is much darker than short literature contact times suggest).
 */
inline constexpr double kContactMidi[] = {21, 36, 48, 60, 72, 84, 96, 108};
inline constexpr double kContactMs[] = {4.2, 3.4, 2.8, 2.3, 1.8, 1.6, 1.3, 1.0};
inline constexpr double kContactReferenceSpeed = 2.0;  ///< m/s (mezzo-forte).

/** Strike position as a fraction of the speaking length. */
inline constexpr double kStrikeMidi[] = {21, 64, 84, 96, 108};
inline constexpr double kStrikeRatio[] = {0.125, 0.12, 0.095, 0.075, 0.06};

/** Quill release force (N) at hardness 0.5 for a mid-range string (harpsichord excitation). */
inline constexpr double kPluckForce = 30.0;

/** Reference instrument length (m) the scale design describes (concert grand). */
inline constexpr double kReferenceSizeM = 2.74;

/** Hammer speed range mapped from MIDI velocity (m/s). */
inline constexpr double kHammerSpeedMin = 0.35;
inline constexpr double kHammerSpeedMax = 6.0;

// ---- Losses and bridge coupling -------------------------------------------------------------

/**
 * Frequency-independent string loss b1 (1/s) and frequency-squared loss b3 (s) per key.
 * b1 is fitted to the late (aftersound) decay of partials 1-6; b3 in the bass to the
 * 1-8 kHz sustain balance (tools/analysis/band_balance.py): bass upper partials must keep
 * ringing for seconds — that metallic shimmer is what separates a piano bass from a bass guitar.
 */
inline constexpr double kLossMidi[] = {21, 45, 48, 60, 72, 84, 96, 108};
inline constexpr double kLossB1[] = {0.06, 0.12, 0.15, 0.20, 0.28, 0.65, 1.0, 0.8};
inline constexpr double kLossB3[] = {0.6e-7, 0.8e-7, 1.0e-7, 1.4e-7, 1.4e-7, 1.2e-7, 1.0e-7, 0.8e-7};

/**
 * Real part of the bridge/soundboard driving-point admittance (s/kg) at mid frequencies.
 * With string impedance Z and fundamental f0 a single string loses energy to the bridge at
 * the rate sigma = 2 f0 Z Re(Y) (amplitude, 1/s).
 */
inline constexpr double kBridgeAdmittance = 4.0e-4;
/**
 * Per-key multiplier of the admittance, fitted to the early (prompt-sound) decay of partial 1.
 * The bass bridge (single/bichords) is far less lossy than the main bridge; the board is most
 * mobile in the middle register and stiffens towards the treble.
 */
inline constexpr double kAdmittanceMidi[] = {21, 36, 42, 45, 48, 60, 72, 84, 96, 108};
inline constexpr double kAdmittanceScale[] = {0.54, 0.41, 0.9, 1.6, 2.4, 3.3, 2.1, 0.8, 0.42, 0.44};
/** Admittance roll-off frequency above which the board becomes stiffer/heavier (Hz). */
inline constexpr double kAdmittanceRolloffHz = 2500.0;
/** Relative random spread of the admittance between partials (soundboard modal irregularity). */
inline constexpr double kAdmittanceSpread = 0.15;
/** Imaginary/real ratio of the bridge admittance (frequency pulling between unison strings). */
inline constexpr double kAdmittanceReactance = 0.3;

// ---- Aftersound mechanisms ------------------------------------------------------------------

/**
 * Horizontal polarisation: the hammer drives the strings vertically, but the bridge couples
 * some energy into the horizontal plane, where the string barely moves the board and so rings
 * on. Modelled as one extra mode per partial: amplitude relative to the vertical in-phase
 * mode, fraction of the bridge loss it experiences, and a small frequency offset (cents).
 */
inline constexpr double kPolarizationLevel = 0.12;
inline constexpr double kPolarizationCoupling = 0.04;
inline constexpr double kPolarizationDetuneCents = 0.25;

/** Random spread of the hammer contact across the strings of a unison (uneven felt wear). */
inline constexpr double kHammerImbalance = 0.08;

/** Damper: decay rate added to a partial of frequency f is kDamperRate * f / (f + kDamperCornerHz). */
inline constexpr double kDamperRate = 40.0;
inline constexpr double kDamperCornerHz = 80.0;

// ---- Longitudinal vibration / phantom partials --------------------------------------------

/**
 * Longitudinal wave speed (m/s): plain steel ~5100 m/s; wound bass strings are slower because
 * the copper winding adds mass but no longitudinal stiffness. f_L1 = c / (2 L): ~0.9 kHz for A0,
 * ~1.5 kHz around C2, ~3.9 kHz at C4 (Conklin; Bank & Sujbert).
 */
inline constexpr double kLongitudinalMidi[] = {21, 40, 56, 108};
inline constexpr double kLongitudinalSpeed[] = {3400, 3600, 5100, 5100};
/** T60 of the longitudinal modes (s). */
inline constexpr double kLongitudinalT60 = 0.6;
/**
 * Drive gain of the tension-modulation term (square of the normalised transverse motion) at
 * phantom = 1, and the share passed broadband (phantom partials at f_m + f_n) vs. through the
 * longitudinal resonances. Fitted to the 1-2 kHz balance of the bass (band_balance.py).
 */
inline constexpr double kPhantomGain = 0.05;
inline constexpr double kPhantomBroadband = 0.35;
/** Key range where the effect is modelled (fades out above: longitudinal modes leave the audio band). */
inline constexpr double kPhantomFadeStartMidi = 60;
inline constexpr double kPhantomFadeEndMidi = 84;

// ---- Treble voicing --------------------------------------------------------------------------

/**
 * Voicing low-pass applied to the partial weights: g(f) = 1 / sqrt(1 + (f / fc)^8) with
 * fc = ratio * f1. It stands for what a voicer does to treble hammers (needling the felt) and
 * for the weak high-frequency radiation of the stiff treble bridge region: both reference
 * pianos radiate an almost pure fundamental above C6, which a bare hammer/string model cannot
 * produce. Tabulated as log10(ratio); 2.0 (ratio 100) means "no effect".
 */
inline constexpr double kVoicingMidi[] = {21, 72, 80, 84, 96, 108};
inline constexpr double kVoicingLog10Ratio[] = {2.0, 2.0, 0.65, 0.42, 0.14, 0.08};

// ---- Output balance -------------------------------------------------------------------------

// Per-key level trims live in the generated VoicingTable.h (tools/analysis/voice_keys.py).

/** Global scaling from bridge force (N) to output units. */
inline constexpr double kOutputScale = 2.5e-3;

}  // namespace hk::calib

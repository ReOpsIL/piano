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

/**
 * Inharmonicity curve (log10 B by MIDI note) of the 9-ft concert grand. Fitted key by key to a
 * Steinway Model D (Pianoteq 9 NY Steinway D, all 88 keys) in the bass and middle; the long
 * Model D bass strings are far less stiff than those of the shorter reference grands (Steinway B,
 * Yamaha C5), whose values were used before and made the bass twangy and spring-like.
 */
inline constexpr double kInharmonicityMidi[] = {21, 24, 30, 33, 36, 39, 45, 48, 60, 72, 84, 96, 108};
inline constexpr double kInharmonicityLog10[] = {-3.85, -4.05, -4.21, -4.34, -4.29, -4.21, -4.06, -3.92,
                                                 -3.46, -2.98, -2.52, -2.05, -1.70};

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
inline constexpr double kContactMs[] = {3.6, 3.5, 2.9, 2.3, 1.8, 1.6, 1.3, 1.0};
inline constexpr double kContactReferenceSpeed = 2.0;  ///< m/s (mezzo-forte).

/** Strike position as a fraction of the speaking length. */
inline constexpr double kStrikeMidi[] = {21, 64, 84, 96, 108};
inline constexpr double kStrikeRatio[] = {0.125, 0.12, 0.095, 0.075, 0.06};

/**
 * Bass hammers: below this key the felt follows a trend rather than the per-key fit. The slope is
 * in log10 of the force at a reference compression, per key going down: bass hammers are softer
 * than mid-range ones, but only a few times over, not by orders of magnitude.
 */
inline constexpr int kBassFeltAnchorMidi = 45;
inline constexpr double kBassFeltSlope = 0.005;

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
 * ringing for seconds. Below F#1 it is higher again: with too little, the top of those notes rang
 * on with the steady metallic zing of a wound guitar string, 7 dB down in 1.5 s against 12-19 dB.
 */
inline constexpr double kLossMidi[] = {21, 27, 31, 45, 48, 60, 72, 84, 96, 108};
inline constexpr double kLossB1[] = {0.06, 0.075, 0.09, 0.12, 0.15, 0.20, 0.28, 0.65, 1.0, 0.8};
inline constexpr double kLossB3[] = {2.4e-7, 2.4e-7, 0.65e-7, 0.8e-7, 1.0e-7, 1.4e-7, 1.4e-7, 1.2e-7, 1.0e-7, 0.8e-7};

/**
 * Real part of the bridge/soundboard driving-point admittance (s/kg) at mid frequencies.
 * With string impedance Z and fundamental f0 a single string loses energy to the bridge at
 * the rate sigma = 2 f0 Z Re(Y) (amplitude, 1/s).
 */
inline constexpr double kBridgeAdmittance = 4.0e-4;
/**
 * Per-key multiplier of the admittance: sets the prompt-sound decay. Fitted with
 * tools/analysis/fit_admittance.py to the early decay of partials 1-6 of all references
 * (Pianoteq Model D, 88 keys; Steinway B and Yamaha C5 recordings). The top two breakpoints are
 * capped: their fit is driven by ~8 kHz partials that cannot be measured reliably.
 */
inline constexpr double kAdmittanceMidi[] = {21, 27, 33, 39, 45, 51, 57, 63, 69, 75, 81, 87, 93, 99, 105, 108};
inline constexpr double kAdmittanceScale[] = {0.602, 0.649, 1.517, 1.975, 1.631, 1.549, 1.364, 1.779, 2.060, 1.127, 0.596, 0.603, 0.556, 0.828, 0.700, 0.750};
/**
 * The low bridge drains the upper-middle partials of A1-C3 too fast at the fitted admittance: their
 * 500-1500 Hz band falls 3-6 dB further in 1.5 s than the Model D's. The board's mobility is lower
 * up there than the fit assumes, so those partials keep this much less of it.
 */
inline constexpr double kBassMidRelief = 0.45;
inline constexpr double kBassMidReliefHz = 850.0;       ///< Centre of the band.
inline constexpr double kBassMidReliefOctaves = 1.0;    ///< Half-width of the band.
inline constexpr double kBassMidReliefTopMidi = 48.0;   ///< Full relief up to C3...
inline constexpr double kBassMidReliefEndMidi = 55.0;   ///< ...and none from G3.
inline constexpr double kBassMidReliefFloorMidi = 30.0; ///< None at or below F#1, full from A1.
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

/**
 * Aliquot string: first key it appears on, partials modelled, its bridge coupling relative to a
 * struck string, and its level. It takes energy through the bridge rather than from the hammer, so
 * this is the small fraction of the strike that reaches it.
 */
inline constexpr int kFirstAliquotKey = 60;  // C4
inline constexpr int kAliquotPartials = 8;
inline constexpr double kAliquotCoupling = 0.15;
inline constexpr double kAliquotLevel = 0.2;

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
/** T60 of the longitudinal modes (s): short (broad resonance), so phantom components that happen
 * to land on the resonance do not ring out as isolated metallic tones on some keys. */
inline constexpr double kLongitudinalT60 = 0.15;
/**
 * Drive gain of the tension-modulation term (square of the normalised transverse motion) at
 * phantom = 1, and the share passed broadband (phantom partials at f_m + f_n) vs. through the
 * longitudinal resonances. Fitted to the 1-2 kHz balance of the bass (band_balance.py).
 */
inline constexpr double kPhantomGain = 0.05;
inline constexpr double kPhantomBroadband = 0.35;
/** Key range where the effect is modelled (fades out above: longitudinal modes leave the audio band). */
inline constexpr double kPhantomFadeStartMidi = 48;
inline constexpr double kPhantomFadeEndMidi = 72;

// ---- Treble voicing --------------------------------------------------------------------------

/**
 * Voicing low-pass applied to the partial weights: g(f) = 1 / sqrt(1 + (f / fc)^8) with
 * fc = ratio * f1. It stands for what a voicer does to treble hammers (needling the felt) and
 * for the weak high-frequency radiation of the stiff treble bridge region: both reference
 * pianos radiate an almost pure fundamental above C6, which a bare hammer/string model cannot
 * produce. Tabulated as log10(ratio); 2.0 (ratio 100) means "no effect".
 */
inline constexpr double kVoicingMidi[] = {21, 72, 80, 84, 96, 108};
inline constexpr double kVoicingLog10Ratio[] = {2.0, 2.0, 0.85, 0.6, 0.3, 0.22};

// ---- Output balance -------------------------------------------------------------------------

// Per-key level trims live in the generated VoicingTable.h (tools/analysis/voice_keys.py).

/** Global scaling from bridge force (N) to output units. */
inline constexpr double kOutputScale = 2.5e-3;

}  // namespace hk::calib

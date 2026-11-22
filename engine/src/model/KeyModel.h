/**
 * @file KeyModel.h
 * @brief Precomputed modal synthesis coefficients for every key of the piano.
 *
 * A KeyModel is everything the audio thread needs to make a key sound:
 * the per-mode discrete-time recursion coefficients, input weights for the
 * hammer force, damper rates and the sympathetic-resonance subset. Models are
 * built on the worker thread (ModelBuilder) whenever a structural parameter
 * changes, and published as an immutable ModelSet.
 *
 * Discretisation (per mode k, complex state xi_k, real force F[n]):
 *
 *     xi_k[n+1] = a_k * xi_k[n] + c_k * F[n]        output y[n] = sum_k Re(xi_k[n])
 *
 * a_k = exp(lambda_k / fs) is the exact pole of the continuous mode and
 * c_k = W_k (a_k - 1) / lambda_k is the exact zero-order-hold response to a
 * force held constant over one sample. W_k folds together the hammer-to-string
 * projection, the strike position, the eigenvector projections of the coupled
 * unison and the string-to-bridge output weight, so the output is a plain sum.
 */
#pragma once

#include "model/CalibrationData.h"

#include <array>
#include <cstdint>
#include <memory>

#include "dsp/Simd.h"
#include "model/KeyDesign.h"

namespace hk {

class HammerSimulator;

/** Maximum number of modes (all strings of a unison) per key. */
inline constexpr int32_t kMaxModesPerKey = 480;
/** Maximum number of partials of a key that take part in sympathetic resonance. */
inline constexpr int32_t kMaxSympatheticModes = 24;

/** String-level parameters for a model build (subset of the parameter store). */
struct StringParams {
    double unisonDetuneCents = 0.5;
    double bridgeCoupling = 1.0;  ///< Multiplier for the bridge admittance.
    double sustain = 1.0;         ///< Divides the internal string losses.
    double hfDamping = 1.0;       ///< Multiplies the frequency-dependent loss b3.
    double octaveChoir = 0.0;     ///< Level of an extra single string an octave up (harpsichord 4').
    double polarization = calib::kPolarizationLevel;       ///< Sideways vibration level.
    double reactance = calib::kAdmittanceReactance;        ///< Bridge reactance / resistance.
    double admittanceSpread = calib::kAdmittanceSpread;    ///< Partial-to-partial board irregularity.
    double hammerImbalance = calib::kHammerImbalance;      ///< Hammer contact spread across a unison.
    double aliquot = 0.0;                                  ///< Level of the sympathetic fourth string.
    // Calibration: multipliers of the fitted constants (1 = as fitted) and two corner frequencies.
    double trebleVoicing = 1.0;      ///< Corner of the treble voicing low-pass.
    double keyTrims = 1.0;           ///< Share of the fitted per-key loudness trims.
    double sidewaysCoupling = 1.0;   ///< Bridge loss of the horizontal polarisation.
    double sidewaysDetune = 1.0;     ///< Frequency offset of the horizontal polarisation.
    double phantomSpread = 1.0;      ///< Broadband share of the phantom partials.
    double bassRelief = 1.0;         ///< Bass mid-band relief of the bridge loss.
    double damperCornerHz = calib::kDamperCornerHz;         ///< Damper rate corner.
    double bridgeRolloffHz = calib::kAdmittanceRolloffHz;   ///< Admittance roll-off.
};

/** Coefficients of a bank of complex one-pole modes (structure of arrays, SIMD padded). */
struct ModeArrays {
    int32_t count = 0;   ///< Number of real modes.
    int32_t padded = 0;  ///< count rounded up to the SIMD width.
    AlignedBuffer ar, ai;  ///< Pole a_k.
    AlignedBuffer cr, ci;  ///< Input coefficient c_k.

    void allocate(int32_t n) {
        count = n;
        padded = static_cast<int32_t>(padToSimd(static_cast<size_t>(n)));
        ar.resize(static_cast<size_t>(padded));
        ai.resize(static_cast<size_t>(padded));
        cr.resize(static_cast<size_t>(padded));
        ci.resize(static_cast<size_t>(padded));
    }
};

/** Complete synthesis model of one key. */
struct KeyModel {
    KeyDesign design;

    /// String modes. `strings.cr/ci` hold the input weights when all strings are struck.
    ModeArrays strings;
    /// Input weights when only the *last* string of the unison is struck (una corda blending).
    AlignedBuffer cLastR, cLastI;
    /// Damper decay rate per mode divided by the sample rate (sigma_d / fs).
    AlignedBuffer damperRate;
    /// Response of each mode to bridge motion caused by *other* sounding strings (two-way
    /// string coupling); same normalisation as the sympathetic resonators (ZOH coefficient).
    AlignedBuffer driveR, driveI;
    int32_t partialCount = 0;

    /// Sympathetic resonator subset: in-phase unison mode of the lowest partials, driven by the bridge.
    ModeArrays sympathetic;
    AlignedBuffer sympatheticDamperRate;

    /// Linear output scale of this key (incl. voicing trim): the non-linear terms work on the
    /// motion *before* this gain so their strength follows playing dynamics, not loudness trims.
    float outputGain = 1.0f;
    /// Longitudinal resonances (first two modes) driven by the squared transverse motion.
    std::array<float, 2> longAr{}, longAi{}, longC{};
    float phantomWeight = 0.0f;  ///< 0 above the modelled range.
    /// Share of the phantom drive passed broadband rather than through the longitudinal resonances.
    float phantomBroadband = static_cast<float>(calib::kPhantomBroadband);

    /// Lowest-partial decay time (s) of the aftersound and prompt sound, for diagnostics/UI.
    double promptT60 = 0.0;
    double aftersoundT60 = 0.0;
};

/** The 88 key models of one instrument configuration, immutable once published. */
struct ModelSet {
    double sampleRate = 48000.0;
    uint32_t generation = 0;
    std::array<KeyModel, 88> keys;
};

/**
 * Builds the full instrument model. Heavy (tens of ms): call from the worker thread.
 * @param hammerSim Simulator used to fit felt stiffness (its sample rate must equal `sampleRate`).
 */
std::unique_ptr<ModelSet> buildModelSet(const DesignParams& design, const StringParams& strings,
                                        double sampleRate, HammerSimulator& hammerSim);

/** Builds a single key (exposed for tests and the offline tools). */
void buildKeyModel(KeyModel& model, int32_t index, const DesignParams& design, const StringParams& strings,
                   double sampleRate, HammerSimulator& hammerSim, double feltStiffness = 0.0);

/**
 * Fitted felt stiffness of all 88 keys, smoothed across neighbouring keys: the fit is done
 * per key, then log of the force at a reference compression (comparable between keys with
 * different felt exponents) is median-filtered and averaged so no single hammer stands out.
 */
std::array<double, 88> fitHammerSet(const DesignParams& design, HammerSimulator& hammerSim);

}  // namespace hk

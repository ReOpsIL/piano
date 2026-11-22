/**
 * @file Hammer.cpp
 * @brief Hammer / string interaction simulation (see Hammer.h for the physics).
 */
#include "model/Hammer.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"
#include "model/CalibrationData.h"

namespace hk {
namespace {
constexpr double kTargetSimRate = 384000.0;
constexpr double kMaxSimulationMs = 16.0;
constexpr double kSeparationHoldMs = 0.6;   ///< Stop once separated (and receding) this long.
constexpr double kReflection = 0.985;       ///< |r| at agraffe/bridge (velocity waves invert).
/**
 * Returning waves are low-passed (2 poles). A stiff string disperses the reflected pulse —
 * high frequencies travel faster and smear out — and the terminations absorb them, so the
 * wave that comes back to the hammer is smoother than the one that left. Smearing grows with
 * the distance travelled, so each side's cutoff is kReflectionCutoffHarmonic * f0 divided by
 * the segment's share of the string: the long bridge side is filtered strongly, the short
 * agraffe side (a stiff "spring" in the treble) hardly at all. Without this, forte treble
 * pulses get jagged steps and sound glassy.
 */
constexpr double kReflectionCutoffHarmonic = 4.0;
constexpr double kReferenceCompression = 4e-4;  ///< m; pivot for the hardening knob.
}  // namespace

double velocityToHammerSpeed(double velocity, double curve, double softest, double hardest) noexcept {
    const double v = std::clamp(velocity, 0.0, 1.0);
    const double shaped = std::pow(v, std::max(0.05, curve));
    // Exponential map: equal velocity steps are roughly equal loudness steps.
    const double low = calib::kHammerSpeedMin * softest;
    const double high = std::max(low, calib::kHammerSpeedMax * hardest);
    return low * std::pow(high / low, shaped);
}

HammerSimulator::HammerSimulator(double sampleRate)
    : fs_(sampleRate),
      oversample_(std::max(2, static_cast<int32_t>(std::ceil(kTargetSimRate / sampleRate)))),
      fsSim_(sampleRate * oversample_) {
    const auto steps = static_cast<uint32_t>(kMaxSimulationMs * 1e-3 * fsSim_) + 8;
    uint32_t size = 1;
    while (size < steps) size <<= 1;
    leftWave_.assign(size, 0.0f);
    rightWave_.assign(size, 0.0f);
    mask_ = size - 1;
}

void HammerSimulator::simulate(const KeyDesign& key, const HammerStrike& strike, ForcePulse& out) noexcept {
    run(key, strike, key.hammer.stiffness, &out);
}

void HammerSimulator::simulatePluck(const KeyDesign& key, const HammerStrike& strike, ForcePulse& out) noexcept {
    // Normalised key speed 0..1 (the harpsichord is nearly touch-insensitive, but not entirely).
    const double speedNorm = std::clamp((strike.speed - calib::kHammerSpeedMin) /
                                            (calib::kHammerSpeedMax - calib::kHammerSpeedMin), 0.0, 1.0);
    const double quill = std::pow(std::max(1e-3, strike.stiffnessScale * key.hammer.stiffnessTrim), 0.3);
    const double releaseForce = calib::kPluckForce * quill * (0.85 + 0.3 * speedNorm) *
                                std::sqrt(key.impedance / 2.2);  // heavier strings need firmer quills
    const double rampSec = std::clamp(0.004 * std::sqrt(2.0 / std::max(0.3, strike.speed)), 0.0015, 0.008);
    const double slipSec = 0.00007 / quill;  // a quill slips off in well under 0.1 ms

    const auto rampSamples = static_cast<int32_t>(rampSec * fs_);
    const auto slipSamples = std::max<int32_t>(1, static_cast<int32_t>(slipSec * fs_));
    const int32_t total = std::min(ForcePulse::kCapacity, rampSamples + slipSamples);
    for (int32_t i = 0; i < total; ++i) {
        double f;
        if (i < rampSamples) {
            f = releaseForce * static_cast<double>(i + 1) / static_cast<double>(rampSamples);
        } else {
            const double t = static_cast<double>(i - rampSamples + 1) / static_cast<double>(slipSamples);
            f = releaseForce * 0.5 * (1.0 + std::cos(kPi * std::min(1.0, t)));
        }
        out.force[static_cast<size_t>(i)] = static_cast<float>(f);
    }
    out.length = total;
    out.contactMs = (rampSec + slipSec) * 1e3;
    out.peakForceN = releaseForce;
}

double HammerSimulator::fitStiffness(const KeyDesign& key) noexcept {
    HammerStrike ref;
    ref.speed = calib::kContactReferenceSpeed;
    ref.struckStrings = key.stringCount;
    const double target = key.hammer.contactTimeMs;

    // Fit on the *first* contact: re-contacts after the hammer bounces are not monotonic in K
    // and made the old bisection run away to absurd stiffness on some keys (metallic, plinky
    // notes). Bracket on a coarse grid, then bisect. Remaining key-to-key irregularity (a
    // returning wave can cut a contact short on some keys) is removed by smoothing the felt
    // across neighbouring keys in buildModelSet, as a voicer evens out a set of hammers.
    auto firstContact = [&](double log10K) {
        double first = 0.0;
        run(key, ref, std::pow(10.0, log10K), nullptr, &first);
        return first;
    };
    double lo = 5.0, hi = 5.0;
    for (double g = 5.0; g <= 15.0; g += 0.25) {
        hi = g;
        if (firstContact(g) <= target) break;
        lo = g;
    }
    for (int i = 0; i < 24; ++i) {
        const double mid = 0.5 * (lo + hi);
        if (firstContact(mid) > target) lo = mid; else hi = mid;
    }
    return std::pow(10.0, 0.5 * (lo + hi));
}

double HammerSimulator::run(const KeyDesign& key, const HammerStrike& strike, double stiffness,
                            ForcePulse* out, double* firstContactMs, bool reflections) noexcept {
    const double dt = 1.0 / fsSim_;
    const double mass = key.hammer.massKg * key.hammer.massTrim * std::max(0.1, strike.massScale);
    const double p = std::clamp(key.hammer.exponent + key.hammer.exponentTrim + strike.exponentOffset, 1.5, 5.0);
    // Keep the force at the reference compression unchanged when p is offset (hardening knob).
    const double k = stiffness * key.hammer.stiffnessTrim * std::max(1e-3, strike.stiffnessScale) *
                     std::pow(kReferenceCompression, key.hammer.exponent - p);
    const double alpha = key.hammer.hysteresis;
    const double twoZ = 2.0 * key.impedance * std::max(0.5, strike.struckStrings);

    // Round-trip travel times from the strike point to each termination, in simulation steps.
    const double roundTripLeft = key.strikeRatio / key.f0 * fsSim_;
    const double roundTripRight = (1.0 - key.strikeRatio) / key.f0 * fsSim_;
    const auto maxSteps = static_cast<int32_t>(kMaxSimulationMs * 1e-3 * fsSim_);
    const auto holdSteps = static_cast<int32_t>(kSeparationHoldMs * 1e-3 * fsSim_);
    const bool leftReturns = reflections && roundTripLeft < static_cast<double>(mask_ - 2);
    const bool rightReturns = reflections && roundTripRight < static_cast<double>(mask_ - 2);

    auto readDelayed = [this](const std::vector<float>& buf, int32_t t, double delay) -> double {
        const double pos = static_cast<double>(t) - delay;
        if (pos < 0.0) return 0.0;
        const auto i0 = static_cast<uint32_t>(pos);
        const double frac = pos - static_cast<double>(i0);
        const double a = buf[i0 & mask_];
        const double b = buf[(i0 + 1) & mask_];
        return a + (b - a) * frac;
    };

    double yHammer = 0.0, vHammer = strike.speed;
    double yString = 0.0, vString = 0.0;
    // Two cascaded one-pole low-passes per side model dispersion + termination losses.
    auto sideCoeff = [&](double segmentShare) {
        const double cutoff = std::min(0.2 * fsSim_, kReflectionCutoffHarmonic * key.f0 / segmentShare);
        return std::exp(-kTwoPi * cutoff / fsSim_);
    };
    const double lpLeft = sideCoeff(key.strikeRatio);
    const double lpRight = sideCoeff(1.0 - key.strikeRatio);
    double reflL = 0.0, reflR = 0.0, reflL1 = 0.0, reflR1 = 0.0;
    int32_t contactStart = -1, lastContact = -1, separatedFor = 0, firstEnd = -1;
    double peak = 0.0;
    double sampleAccum = 0.0;
    int32_t subStep = 0, outIndex = 0;

    for (int32_t t = 0; t < maxSteps; ++t) {
        // Returning (reflected, inverted) waves arriving at the strike point.
        const double inL =
            leftReturns ? -kReflection * key.hammer.reflectionScale * readDelayed(leftWave_, t, roundTripLeft) : 0.0;
        const double inR =
            rightReturns ? -kReflection * key.hammer.reflectionScale * readDelayed(rightWave_, t, roundTripRight) : 0.0;
        reflL1 = inL + lpLeft * (reflL1 - inL);
        reflR1 = inR + lpRight * (reflR1 - inR);
        reflL = reflL1 + lpLeft * (reflL - reflL1);
        reflR = reflR1 + lpRight * (reflR - reflR1);

        // The felt's damping term depends on how fast it is being compressed, and so on the string's
        // velocity, which the force itself sets in this same instant (the string moves away at
        // F / 2Z):
        //     F = Fs (1 + alpha (vHammer - passing - F / 2Z)),   Fs = K c^p
        // That is linear in F, so it is solved exactly here. Taking the string's velocity from the
        // step before instead closes a loop of gain alpha Fs / 2Z through a one-step delay. At
        // fortissimo in the treble that gain passes 1, and the force then flipped between zero and
        // two or three times its value at every step: jagged pulses, and single keys that came out
        // 13 dB louder than their neighbours with a hard, heavy hammer.
        const double compression = yHammer - yString;
        const double passing = reflL + reflR;
        double force = 0.0;
        if (compression > 0.0) {
            const double spring = k * std::pow(compression, p);
            force = std::max(0.0, spring * (1.0 + alpha * (vHammer - passing)) / (1.0 + alpha * spring / twoZ));
        }

        // Point force on a string: emits F/2Z each way on top of the passing waves.
        const double emitted = force / twoZ;
        vString = passing + emitted;
        leftWave_[static_cast<uint32_t>(t) & mask_] = static_cast<float>(reflR + emitted);
        rightWave_[static_cast<uint32_t>(t) & mask_] = static_cast<float>(reflL + emitted);

        yString += vString * dt;
        vHammer -= force / mass * dt;
        yHammer += vHammer * dt;

        if (force > 0.0) {
            if (contactStart < 0) contactStart = t;
            lastContact = t;
            separatedFor = 0;
            peak = std::max(peak, force);
        } else if (contactStart >= 0) {
            if (firstEnd < 0) firstEnd = t;
            ++separatedFor;
            if (separatedFor > holdSteps && vHammer < vString) break;
        }

        if (out != nullptr) {
            sampleAccum += force;
            if (++subStep == oversample_) {
                if (outIndex < ForcePulse::kCapacity) {
                    out->force[static_cast<size_t>(outIndex++)] = static_cast<float>(sampleAccum / oversample_);
                }
                sampleAccum = 0.0;
                subStep = 0;
            }
        }
    }

    // The ring buffers are re-used: clear the region written in this run.
    std::fill(leftWave_.begin(), leftWave_.end(), 0.0f);
    std::fill(rightWave_.begin(), rightWave_.end(), 0.0f);

    const double contactMs = contactStart >= 0 ? (lastContact - contactStart + 1) * dt * 1e3 : 0.0;
    if (firstContactMs != nullptr) {
        const int32_t end = firstEnd >= 0 ? firstEnd : lastContact + 1;
        *firstContactMs = contactStart >= 0 ? (end - contactStart) * dt * 1e3 : 0.0;
    }
    if (out != nullptr) {
        // Trim trailing zeros.
        while (outIndex > 0 && out->force[static_cast<size_t>(outIndex - 1)] == 0.0f) --outIndex;
        out->length = outIndex;
        out->contactMs = contactMs;
        out->firstContactMs = contactStart >= 0 ? ((firstEnd >= 0 ? firstEnd : lastContact + 1) - contactStart) * dt * 1e3 : 0.0;
        out->peakForceN = peak;
    }
    return contactMs;
}

}  // namespace hk

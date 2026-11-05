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

double velocityToHammerSpeed(double velocity, double curve) noexcept {
    const double v = std::clamp(velocity, 0.0, 1.0);
    const double shaped = std::pow(v, std::max(0.05, curve));
    // Exponential map: equal velocity steps are roughly equal loudness steps.
    return calib::kHammerSpeedMin * std::pow(calib::kHammerSpeedMax / calib::kHammerSpeedMin, shaped);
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

double HammerSimulator::fitStiffness(const KeyDesign& key) noexcept {
    HammerStrike ref;
    ref.speed = calib::kContactReferenceSpeed;
    ref.struckStrings = key.stringCount;
    const double target = key.hammer.contactTimeMs;

    // Contact time decreases monotonically with K: bisect on log10(K).
    double lo = 5.0, hi = 15.0;
    for (int i = 0; i < 30; ++i) {
        const double mid = 0.5 * (lo + hi);
        const double t = run(key, ref, std::pow(10.0, mid), nullptr);
        if (t > target) lo = mid; else hi = mid;
    }
    return std::pow(10.0, 0.5 * (lo + hi));
}

double HammerSimulator::run(const KeyDesign& key, const HammerStrike& strike, double stiffness,
                            ForcePulse* out) noexcept {
    const double dt = 1.0 / fsSim_;
    const double mass = key.hammer.massKg * std::max(0.1, strike.massScale);
    const double p = std::clamp(key.hammer.exponent + strike.exponentOffset, 1.5, 5.0);
    // Keep the force at the reference compression unchanged when p is offset (hardening knob).
    const double k = stiffness * std::max(1e-3, strike.stiffnessScale) *
                     std::pow(kReferenceCompression, key.hammer.exponent - p);
    const double alpha = key.hammer.hysteresis;
    const double twoZ = 2.0 * key.impedance * std::max(0.5, strike.struckStrings);

    // Round-trip travel times from the strike point to each termination, in simulation steps.
    const double roundTripLeft = key.strikeRatio / key.f0 * fsSim_;
    const double roundTripRight = (1.0 - key.strikeRatio) / key.f0 * fsSim_;
    const auto maxSteps = static_cast<int32_t>(kMaxSimulationMs * 1e-3 * fsSim_);
    const auto holdSteps = static_cast<int32_t>(kSeparationHoldMs * 1e-3 * fsSim_);
    const bool leftReturns = roundTripLeft < static_cast<double>(mask_ - 2);
    const bool rightReturns = roundTripRight < static_cast<double>(mask_ - 2);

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
    int32_t contactStart = -1, lastContact = -1, separatedFor = 0;
    double peak = 0.0;
    double sampleAccum = 0.0;
    int32_t subStep = 0, outIndex = 0;

    for (int32_t t = 0; t < maxSteps; ++t) {
        // Returning (reflected, inverted) waves arriving at the strike point.
        const double inL = leftReturns ? -kReflection * readDelayed(leftWave_, t, roundTripLeft) : 0.0;
        const double inR = rightReturns ? -kReflection * readDelayed(rightWave_, t, roundTripRight) : 0.0;
        reflL1 = inL + lpLeft * (reflL1 - inL);
        reflR1 = inR + lpRight * (reflR1 - inR);
        reflL = reflL1 + lpLeft * (reflL - reflL1);
        reflR = reflR1 + lpRight * (reflR - reflR1);

        const double compression = yHammer - yString;
        double force = 0.0;
        if (compression > 0.0) {
            const double rate = vHammer - vString;
            force = std::max(0.0, k * std::pow(compression, p) * (1.0 + alpha * rate));
        }

        // Point force on a string: emits F/2Z each way on top of the passing waves.
        const double emitted = force / twoZ;
        vString = reflL + reflR + emitted;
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
    if (out != nullptr) {
        // Trim trailing zeros.
        while (outIndex > 0 && out->force[static_cast<size_t>(outIndex - 1)] == 0.0f) --outIndex;
        out->length = outIndex;
        out->contactMs = contactMs;
        out->peakForceN = peak;
    }
    return contactMs;
}

}  // namespace hk

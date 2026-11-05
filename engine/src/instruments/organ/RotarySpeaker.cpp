/**
 * @file RotarySpeaker.cpp
 * @brief Rotary speaker implementation.
 */
#include "instruments/organ/RotarySpeaker.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {

constexpr double kCrossoverHz = 800.0;
constexpr double kSpeedOfSound = 343.0;
constexpr double kHornRadius = 0.15;  ///< m
constexpr double kDrumRadius = 0.07;  ///< m (effective: the baffle mainly modulates amplitude)
// Rotor speeds (rotations/s) for slow (chorale) and fast (tremolo).
constexpr double kHornRps[2] = {0.80, 6.70};
constexpr double kDrumRps[2] = {0.67, 5.70};
// First-order inertia time constants (s): spin-up and spin-down.
constexpr double kHornTauUp = 0.35, kHornTauDown = 0.6;
constexpr double kDrumTauUp = 1.8, kDrumTauDown = 2.6;
constexpr double kReflectionDelayMs = 1.3;

/** Directivity of the horn towards a mic: strongly beamed. cosine of the off-axis angle. */
inline float hornBeam(float c) noexcept {
    const float facing = 0.5f * (1.0f + c);
    return 0.22f + 0.78f * facing * std::sqrt(facing);
}

}  // namespace

void RotarySpeaker::prepare(double sampleRate) {
    fs_ = sampleRate;
    lowA_.setLowpass(kCrossoverHz, 0.7071, sampleRate);
    lowB_.setLowpass(kCrossoverHz, 0.7071, sampleRate);
    highA_.setHighpass(kCrossoverHz, 0.7071, sampleRate);
    highB_.setHighpass(kCrossoverHz, 0.7071, sampleRate);
    hornResonance_.setPeak(1900.0, 1.2, 3.0, sampleRate);
    hornDelay_.allocate(static_cast<size_t>(0.012 * sampleRate));
    drumDelay_.allocate(static_cast<size_t>(0.006 * sampleRate));
    reset();
    hornSpeed_ = kTwoPi * kHornRps[0];
    drumSpeed_ = kTwoPi * kDrumRps[0];
}

void RotarySpeaker::reset() noexcept {
    lowA_.reset();
    lowB_.reset();
    highA_.reset();
    highB_.reset();
    hornResonance_.reset();
    hornDelay_.clear();
    drumDelay_.clear();
    for (Mic& m : mics_) {
        m.hornShade.reset();
        m.reflectionShade.reset();
    }
}

void RotarySpeaker::process(const float* in, float* left, float* right, int32_t frames) noexcept {
    const RotarySettings& s = settings_;
    const int32_t speed = std::clamp(s.speed, 0, 2);
    const double hornTarget = speed == 2 ? 0.0 : kTwoPi * kHornRps[speed];
    const double drumTarget = speed == 2 ? 0.0 : kTwoPi * kDrumRps[speed];
    const double hornTau = hornTarget > hornSpeed_ ? kHornTauUp : kHornTauDown;
    const double drumTau = drumTarget > drumSpeed_ ? kDrumTauUp : kDrumTauDown;
    const double hornCoeff = 1.0 - std::exp(-1.0 / (hornTau * fs_));
    const double drumCoeff = 1.0 - std::exp(-1.0 / (drumTau * fs_));

    // Microphones: close mics sit wide apart (strong, opposed modulation), far mics converge.
    const float distance = std::clamp(s.micDistance, 0.0f, 1.0f);
    const float spread = static_cast<float>(kPi * 0.5) * (1.0f - 0.55f * distance) * std::clamp(s.width, 0.0f, 1.5f);
    mics_[0].angle = -spread;
    mics_[1].angle = spread;
    const float amDepth = 1.0f - 0.45f * distance;
    const float reflectionGain = 0.25f + 0.35f * distance;
    const float hornGain = s.balance >= 0.0f ? 1.0f : 1.0f + s.balance;
    const float drumGain = s.balance <= 0.0f ? 1.0f : 1.0f - s.balance;
    const float baseDelay = static_cast<float>((0.0015 + 0.002 * distance) * fs_);
    const float hornExcursion = static_cast<float>(kHornRadius / kSpeedOfSound * fs_);
    const float drumExcursion = static_cast<float>(kDrumRadius / kSpeedOfSound * fs_);
    const float reflectionDelay = static_cast<float>(kReflectionDelayMs * 1e-3 * fs_);
    const float mix = std::clamp(s.mix, 0.0f, 1.0f);

    for (int32_t n = 0; n < frames; ++n) {
        const float x = in[n];
        const float low = lowB_.process(lowA_.process(x));
        // LR4 (two cascaded Butterworth sections): the bands are in phase and sum flat.
        const float high = hornResonance_.process(highB_.process(highA_.process(x)));
        hornDelay_.push(high);
        drumDelay_.push(low);

        hornSpeed_ += (hornTarget - hornSpeed_) * hornCoeff;
        drumSpeed_ += (drumTarget - drumSpeed_) * drumCoeff;
        hornAngle_ += hornSpeed_ / fs_;
        drumAngle_ += drumSpeed_ / fs_;
        if (hornAngle_ > kTwoPi) hornAngle_ -= kTwoPi;
        if (drumAngle_ > kTwoPi) drumAngle_ -= kTwoPi;

        float out[2];
        for (size_t m = 0; m < 2; ++m) {
            Mic& mic = mics_[m];
            // --- Horn: Doppler + beaming + direction-dependent brightness.
            const float ch = static_cast<float>(std::cos(hornAngle_ - mic.angle));
            const float hornD = baseDelay + hornExcursion * (1.0f - ch);
            const float beam = 1.0f - amDepth + amDepth * hornBeam(ch);
            const float shade = 0.5f * (1.0f + ch);
            mic.hornShade.setCoefficient(std::exp(-static_cast<float>(kTwoPi) * (2500.0f + 9500.0f * shade) /
                                                  static_cast<float>(fs_)));
            const float direct = mic.hornShade.process(hornDelay_.readFractional(hornD)) * beam;
            // Back of the horn reflecting off the cabinet: opposite phase, later, darker.
            const float rd = baseDelay + reflectionDelay + hornExcursion * (1.0f + ch);
            const float back = 1.0f - amDepth + amDepth * hornBeam(-ch);
            mic.reflectionShade.setCoefficient(0.55f);
            const float reflection = mic.reflectionShade.process(hornDelay_.readFractional(rd)) * back * reflectionGain;

            // --- Drum: mostly amplitude modulation through the rotating baffle.
            const float cd = static_cast<float>(std::cos(drumAngle_ - mic.angle));
            const float drumD = baseDelay + drumExcursion * (1.0f - cd);
            const float drum = drumDelay_.readFractional(drumD) * (1.0f - 0.35f * amDepth * (1.0f - cd) * 0.5f);

            const float rotary = hornGain * (direct + reflection) * 0.8f + drumGain * drum;
            out[m] = mix * rotary + (1.0f - mix) * x;
        }
        left[n] = out[0];
        right[n] = out[1];
    }
}

}  // namespace hk

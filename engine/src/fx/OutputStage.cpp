/**
 * @file OutputStage.cpp
 * @brief Output processing implementation.
 */
#include "fx/OutputStage.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {
constexpr double kEqLowHz = 200.0, kEqMidHz = 1000.0, kEqMidQ = 0.8, kEqHighHz = 4000.0;
constexpr double kTiltPivotHz = 650.0;
constexpr float kLimiterCeiling = 0.97f;  ///< ~ -0.26 dBFS
}  // namespace

void OutputStage::prepare(double sampleRate) {
    fs_ = sampleRate;
    dcL_.setCutoff(12.0, sampleRate);
    dcR_.setCutoff(12.0, sampleRate);
    volume_.setTime(0.02, sampleRate);
    width_.setTime(0.05, sampleRate);
    volume_.snap(1.0f);
    width_.snap(1.0f);
    limiterRelease_ = onePoleCoefficient(0.15, sampleRate);
    currentToneDb_ = 1e9f;
    first_ = true;
    reset();
}

void OutputStage::reset() noexcept {
    dcL_.reset();
    dcR_.reset();
    lowL_.reset();
    lowR_.reset();
    highL_.reset();
    highR_.reset();
    limiterGain_ = 1.0f;
}

void OutputStage::setSettings(const OutputSettings& s) noexcept {
    if (std::abs(s.toneDb - currentToneDb_) > 0.01f) {
        currentToneDb_ = s.toneDb;
        const double half = 0.5 * s.toneDb;
        lowL_.setLowShelf(kTiltPivotHz, -half, fs_);
        lowR_.setLowShelf(kTiltPivotHz, -half, fs_);
        highL_.setHighShelf(kTiltPivotHz, half, fs_);
        highR_.setHighShelf(kTiltPivotHz, half, fs_);
    }
    if (s.eqLowDb != currentEqLow_ || s.eqMidDb != currentEqMid_ || s.eqHighDb != currentEqHigh_) {
        currentEqLow_ = s.eqLowDb;
        currentEqMid_ = s.eqMidDb;
        currentEqHigh_ = s.eqHighDb;
        eqLowL_.setLowShelf(kEqLowHz, s.eqLowDb, fs_);
        eqLowR_.setLowShelf(kEqLowHz, s.eqLowDb, fs_);
        eqMidL_.setPeak(kEqMidHz, kEqMidQ, s.eqMidDb, fs_);
        eqMidR_.setPeak(kEqMidHz, kEqMidQ, s.eqMidDb, fs_);
        eqHighL_.setHighShelf(kEqHighHz, s.eqHighDb, fs_);
        eqHighR_.setHighShelf(kEqHighHz, s.eqHighDb, fs_);
        eqActive_ = s.eqLowDb != 0.0f || s.eqMidDb != 0.0f || s.eqHighDb != 0.0f;
    }
    volume_.setTarget(dbToGain(s.volumeDb));
    width_.setTarget(s.width);
    if (first_) {
        volume_.snap(dbToGain(s.volumeDb));
        width_.snap(s.width);
        first_ = false;
    }
}

void OutputStage::process(float* left, float* right, int32_t frames) noexcept {
    for (int32_t n = 0; n < frames; ++n) {
        float l = highL_.process(lowL_.process(dcL_.process(left[n])));
        float r = highR_.process(lowR_.process(dcR_.process(right[n])));
        if (eqActive_) {
            l = eqHighL_.process(eqMidL_.process(eqLowL_.process(l)));
            r = eqHighR_.process(eqMidR_.process(eqLowR_.process(r)));
        }

        // Mid/side width.
        const float w = width_.next();
        const float mid = 0.5f * (l + r);
        const float side = 0.5f * (l - r) * w;
        const float g = volume_.next();
        l = (mid + side) * g;
        r = (mid - side) * g;

        // Peak limiter: instant attack, smooth release. Only engages on extreme chords.
        const float peak = std::max(std::abs(l), std::abs(r));
        const float needed = peak > kLimiterCeiling ? kLimiterCeiling / peak : 1.0f;
        limiterGain_ = needed < limiterGain_ ? needed : needed + limiterRelease_ * (limiterGain_ - needed);
        l *= limiterGain_;
        r *= limiterGain_;

        left[n] = std::clamp(l, -1.0f, 1.0f);
        right[n] = std::clamp(r, -1.0f, 1.0f);
    }
}

}  // namespace hk

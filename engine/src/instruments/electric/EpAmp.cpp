/**
 * @file EpAmp.cpp
 * @brief Electric piano amplifier implementation.
 */
#include "instruments/electric/EpAmp.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {
constexpr float kBias = 0.18f;  ///< Asymmetry of the tube curve: adds even harmonics.
}

void EpAmp::prepare(double sampleRate) {
    fs_ = sampleRate;
    dc_.setCutoff(25.0, sampleRate);
    presence_.setPeak(900.0, 0.8, 2.0, sampleRate);
    cabinet_.setLowpass(8500.0, 0.6, sampleRate);
    drive_.setTime(0.03, sampleRate);
    depth_.setTime(0.05, sampleRate);
    currentBass_ = currentTreble_ = 1e9f;
    setSettings(settings_);
    reset();
}

void EpAmp::reset() noexcept {
    dc_.reset();
    bass_.reset();
    treble_.reset();
    presence_.reset();
    cabinet_.reset();
}

void EpAmp::setSettings(const EpAmpSettings& s) noexcept {
    settings_ = s;
    if (s.bassDb != currentBass_) {
        currentBass_ = s.bassDb;
        bass_.setLowShelf(160.0, s.bassDb, fs_);
    }
    if (s.trebleDb != currentTreble_) {
        currentTreble_ = s.trebleDb;
        treble_.setHighShelf(2800.0, s.trebleDb, fs_);
    }
    drive_.setTarget(1.0f + 24.0f * s.drive * s.drive);
    depth_.setTarget(std::clamp(s.tremoloDepth, 0.0f, 1.0f));
}

void EpAmp::processPreamp(float* mono, int32_t frames) noexcept {
    const float biasTanh = std::tanh(kBias);
    const float biasSlope = 1.0f - biasTanh * biasTanh;  // d/dx tanh at the bias point
    for (int32_t n = 0; n < frames; ++n) {
        float x = dc_.process(mono[n]);
        const float g = drive_.next();
        // Unity small-signal gain: (tanh(g x + b) - tanh(b)) / (g * tanh'(b)).
        x = (std::tanh(g * x + kBias) - biasTanh) / (g * biasSlope);
        mono[n] = cabinet_.process(presence_.process(treble_.process(bass_.process(x))));
    }
}

void EpAmp::processTremolo(const float* mono, float* left, float* right, int32_t frames) noexcept {
    const double inc = kTwoPi * std::max(0.1f, settings_.tremoloRateHz) / fs_;
    const float width = std::clamp(settings_.width, 0.0f, 1.5f);
    for (int32_t n = 0; n < frames; ++n) {
        const float x = mono[n];
        const float d = depth_.next();
        const float lfo = static_cast<float>(std::sin(phase_));
        phase_ += inc;
        if (phase_ > kTwoPi) phase_ -= kTwoPi;
        if (settings_.stereoTremolo) {
            // Auto-pan: the two speakers are driven in antiphase.
            const float pan = 0.5f * d * width * lfo;
            left[n] = x * (1.0f - 0.25f * d) * (1.0f + pan);
            right[n] = x * (1.0f - 0.25f * d) * (1.0f - pan);
        } else {
            const float gain = 1.0f - 0.5f * d * (1.0f + lfo);
            left[n] = right[n] = x * gain;
        }
    }
}

}  // namespace hk

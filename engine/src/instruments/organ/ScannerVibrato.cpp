/**
 * @file ScannerVibrato.cpp
 * @brief Scanner vibrato implementation.
 */
#include "instruments/organ/ScannerVibrato.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {
constexpr double kScannerHz = 6.9;
constexpr double kDepthMs[4] = {0.0, 0.08, 0.15, 0.26};  ///< Off, V1/C1, V2/C2, V3/C3 (peak).
constexpr double kBaseDelayMs = 0.6;
}  // namespace

void ScannerVibrato::prepare(double sampleRate) {
    fs_ = sampleRate;
    delay_.allocate(static_cast<size_t>(0.004 * sampleRate) + 8);
    depth_.setTime(0.05, sampleRate);
    wet_.setTime(0.05, sampleRate);
    lineFilter_.setCutoff(9000.0, sampleRate);
    reset();
}

void ScannerVibrato::reset() noexcept {
    delay_.clear();
    depth_.snap(0.0f);
    wet_.snap(0.0f);
    lineFilter_.reset();
}

void ScannerVibrato::process(float* buffer, int32_t frames) noexcept {
    const int32_t depthIndex = mode_ == 0 ? 0 : ((mode_ - 1) % 3) + 1;
    const bool chorus = mode_ >= 4;
    depth_.setTarget(static_cast<float>(kDepthMs[depthIndex] * 1e-3 * fs_));
    wet_.setTarget(mode_ == 0 ? 0.0f : (chorus ? 0.5f : 1.0f));
    const double inc = kTwoPi * kScannerHz / fs_;
    const float base = static_cast<float>(kBaseDelayMs * 1e-3 * fs_);

    for (int32_t n = 0; n < frames; ++n) {
        const float x = buffer[n];
        delay_.push(x);
        // The scanner sweep is closer to a triangle than a sine.
        const float tri = static_cast<float>(2.0 / kPi * std::asin(std::sin(phase_)));
        phase_ += inc;
        if (phase_ > kTwoPi) phase_ -= kTwoPi;
        const float d = base + depth_.next() * tri;
        const float vib = lineFilter_.process(delay_.readFractional(std::max(1.0f, d)));
        const float w = wet_.next();
        buffer[n] = (1.0f - w) * x + w * vib;
    }
}

}  // namespace hk

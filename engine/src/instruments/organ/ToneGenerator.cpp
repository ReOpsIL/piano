/**
 * @file ToneGenerator.cpp
 * @brief Tonewheel generator implementation.
 */
#include "instruments/organ/ToneGenerator.h"

#include <cmath>

#include "dsp/MathUtil.h"
#include "dsp/Random.h"

namespace hk {
namespace {
/**
 * Driving gear ratios for the twelve notes C ... B. Multiplied by 20 rev/s
 * (1200 rpm motor) and by the tooth count 2^(octave+1) they give the wheel
 * frequency: e.g. A: 88/64 * 20 * 16 = 440 Hz.
 */
constexpr double kGearRatio[12] = {85.0 / 104.0, 71.0 / 82.0, 67.0 / 73.0, 105.0 / 108.0,
                                   103.0 / 100.0, 84.0 / 77.0, 74.0 / 64.0, 98.0 / 80.0,
                                   96.0 / 74.0,  88.0 / 64.0, 67.0 / 46.0, 108.0 / 70.0};
constexpr double kShaftRps = 20.0;
}  // namespace

void ToneGenerator::prepare(double sampleRate, double a4Hz) {
    fs_ = sampleRate;
    for (int32_t i = 0; i <= kTableSize; ++i) {
        sine_[static_cast<size_t>(i)] = static_cast<float>(std::sin(kTwoPi * i / kTableSize));
    }
    Random rng(0x70E3EEull);
    for (int32_t w = 0; w < kWheels; ++w) {
        const int32_t note = w % 12;
        const int32_t octave = w / 12;
        frequency_[static_cast<size_t>(w)] = kShaftRps * kGearRatio[note] * std::exp2(octave + 1);
        // Wheel-to-wheel level spread (+-1 dB) and the softer top wheels.
        double db = 1.0 * rng.bipolar();
        if (w > 60) db -= 0.08 * (w - 60);
        level_[static_cast<size_t>(w)] = static_cast<float>(std::pow(10.0, db / 20.0));
        third_[static_cast<size_t>(w)] = w < 12 ? 0.07f : (w < 36 ? 0.025f : 0.008f);
        phase_[static_cast<size_t>(w)] = static_cast<float>(rng.uniform());
    }
    setTuning(a4Hz);
}

void ToneGenerator::setTuning(double a4Hz) noexcept {
    tuning_ = a4Hz / 440.0;
    for (int32_t w = 0; w < kWheels; ++w) {
        double f = frequency_[static_cast<size_t>(w)] * tuning_;
        if (f > 0.45 * fs_) f = 0.0;  // above Nyquist margin: silent (only at very low rates)
        increment_[static_cast<size_t>(w)] = static_cast<float>(f / fs_);
    }
}

float ToneGenerator::tick(const float* gain) noexcept {
    float out = 0.0f;
    for (int32_t w = 0; w < kWheels; ++w) {
        const auto i = static_cast<size_t>(w);
        float p = phase_[i] + increment_[i];
        p -= std::floor(p);
        phase_[i] = p;
        const float g = gain[w];
        if (g == 0.0f) continue;
        // Table lookup with linear interpolation, plus a little third harmonic.
        const float x = p * kTableSize;
        const auto j = static_cast<int32_t>(x);
        const float f = x - static_cast<float>(j);
        const float s1 = sine_[static_cast<size_t>(j)] + f * (sine_[static_cast<size_t>(j + 1)] - sine_[static_cast<size_t>(j)]);
        float p3 = 3.0f * p;
        p3 -= std::floor(p3);
        const float s3 = sine_[static_cast<size_t>(p3 * kTableSize)];
        out += g * level_[i] * (s1 + third_[i] * s3);
    }
    return out;
}

}  // namespace hk

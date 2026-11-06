/**
 * @file CaseBody.cpp
 * @brief Modal bank of the piano case.
 */
#include "fx/CaseBody.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"
#include "dsp/Random.h"

namespace hk {
namespace {

constexpr double kLowHz = 32.0, kHighHz = 330.0;
constexpr double kFlatRingHz = 125.0;  ///< Ring time is flat below this and falls as 1/f above it.
constexpr double kWeightLow = 0.3, kWeightPeak = 1.7;  ///< The references rise toward 100 Hz.
constexpr double kWeightHigh = 0.6;                    ///< ...and the board takes over above that.
constexpr float kStrikeLevel = 0.03f;  ///< Fitted against the 25-100 Hz bands of the references.
constexpr float kDriveLevel = 0.00064f;  ///< Bridge to case, fitted with band_balance.py.
constexpr float kQuiet = 1e-7f;        ///< Below this the case is at rest and the bank sleeps.

}  // namespace

void CaseBody::prepare(double sampleRate) {
    fs_ = sampleRate;
    Random rng(0xCA5Eull);
    for (size_t i = 0; i < modes_.size(); ++i) {
        Mode& mode = modes_[i];
        // Evenly spread on a log scale, then nudged: a real case has no regular series.
        const double position = (static_cast<double>(i) + 0.8 * rng.uniform()) / static_cast<double>(kModes);
        const double hz = kLowHz * std::pow(kHighHz / kLowHz, position);
        mode.baseHz = static_cast<float>(hz);
        const double rise = std::clamp((hz - kLowHz) / (kFlatRingHz - kLowHz), 0.0, 1.0);
        const double fall = std::clamp((hz - kFlatRingHz) / (kHighHz - kFlatRingHz), 0.0, 1.0);
        mode.weight = static_cast<float>(hz <= kFlatRingHz ? kWeightLow + (kWeightPeak - kWeightLow) * rise
                                                           : kWeightPeak + (kWeightHigh - kWeightPeak) * fall);
        mode.polarity = i % 2 == 0 ? 1.0f : -1.0f;
        const float pan = 0.6f * rng.bipolar();
        mode.left = std::sqrt(0.5f * (1.0f - pan));
        mode.right = std::sqrt(0.5f * (1.0f + pan));
    }
    size_ = ring_ = -1.0f;
    wood_ = -2.0f;
    setShape(1.0f, 1.0f, 0.0f);
    reset();
}

void CaseBody::reset() noexcept {
    for (Mode& mode : modes_) mode.re = mode.im = 0.0f;
    ringing_ = false;
}

void CaseBody::setShape(float sizeRatio, float ringSec, float wood) noexcept {
    if (sizeRatio == size_ && ringSec == ring_ && wood == wood_) return;
    size_ = sizeRatio;
    ring_ = ringSec;
    wood_ = wood;
    const double stiffness = std::exp2(0.25 * static_cast<double>(wood));
    for (Mode& mode : modes_) {
        const double base = static_cast<double>(mode.baseHz);
        const double hz = std::clamp(base * stiffness / static_cast<double>(sizeRatio), 8.0, 0.2 * fs_);
        // Hard wood holds its upper modes longer and gives them more level.
        const double loss = std::max(1.0, hz / kFlatRingHz);
        const double t60 = std::max(0.01, static_cast<double>(ringSec) * std::pow(loss, -1.0 + 0.6 * wood));
        const double sigma = kLn1000 / t60;
        const double decay = std::exp(-sigma / fs_);
        const double omega = kTwoPi * hz / fs_;
        mode.cosine = static_cast<float>(decay * std::cos(omega));
        mode.sine = static_cast<float>(decay * std::sin(omega));
        const double tilt = std::pow(base / kFlatRingHz, 0.5 * static_cast<double>(wood));
        // The deepest modes take little from the strings: a strong fundamental in the low bass is
        // what makes a piano sound like a bass guitar. A strike still shakes them in full.
        const double reach = std::min(1.0, base / kFlatRingHz);
        mode.input = static_cast<float>(mode.polarity * mode.weight * reach * tilt * std::sqrt(sigma / kLn1000));
    }
}

void CaseBody::strike(float amount) noexcept {
    for (Mode& mode : modes_) mode.re += kStrikeLevel * amount * mode.polarity * mode.weight;
    ringing_ = true;
}

void CaseBody::process(const float* drive, float level, float* left, float* right, int32_t frames) noexcept {
    float peak = 0.0f;
    for (int32_t n = 0; n < frames; ++n) peak = std::max(peak, std::abs(drive[n]));
    if (peak > kQuiet) ringing_ = true;
    if (!ringing_) return;

    float energy = 0.0f;
    for (Mode& mode : modes_) {
        float re = mode.re, im = mode.im;
        const float input = kDriveLevel * mode.input;
        const float gainL = level * mode.left, gainR = level * mode.right;
        for (int32_t n = 0; n < frames; ++n) {
            const float next = mode.cosine * re - mode.sine * im + input * drive[n];
            im = mode.sine * re + mode.cosine * im;
            re = next;
            left[n] += gainL * re;
            right[n] += gainR * re;
        }
        mode.re = re;
        mode.im = im;
        energy += std::abs(re) + std::abs(im);
    }
    ringing_ = energy > kQuiet || peak > kQuiet;
}

}  // namespace hk

/**
 * @file EffectsRack.cpp
 * @brief Phaser, chorus and tape-delay implementations.
 */
#include "fx/EffectsRack.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {
constexpr double kPhaserLowHz = 200.0, kPhaserHighHz = 3000.0;
constexpr float kPhaserFeedback = 0.45f;
constexpr double kChorusBaseMs = 7.0, kChorusDepthMs = 2.5;
constexpr double kMaxEchoMs = 1000.0;
}  // namespace

void EffectsRack::prepare(double sampleRate) {
    fs_ = sampleRate;
    chorusL_.allocate(static_cast<size_t>((kChorusBaseMs + kChorusDepthMs + 2.0) * 1e-3 * sampleRate));
    chorusR_.allocate(static_cast<size_t>((kChorusBaseMs + kChorusDepthMs + 2.0) * 1e-3 * sampleRate));
    chorusToneL_.setCutoff(7000.0, sampleRate);
    chorusToneR_.setCutoff(7000.0, sampleRate);
    echoL_.allocate(static_cast<size_t>((kMaxEchoMs + 10.0) * 1e-3 * sampleRate));
    echoR_.allocate(static_cast<size_t>((kMaxEchoMs + 10.0) * 1e-3 * sampleRate));
    echoLowL_.setLowpass(3800.0, 0.7071, sampleRate);
    echoLowR_.setLowpass(3800.0, 0.7071, sampleRate);
    echoHighL_.setHighpass(160.0, 0.7071, sampleRate);
    echoHighR_.setHighpass(160.0, 0.7071, sampleRate);
    for (SmoothedValue* v : {&phaserMix_, &chorusMix_, &echoMix_}) v->setTime(0.05, sampleRate);
    echoTime_.setTime(0.2, sampleRate);
    echoTime_.snap(static_cast<float>(settings_.delayMs * 1e-3 * sampleRate));
    echoWindow_ = static_cast<int32_t>((kMaxEchoMs + 10.0) * 1e-3 * sampleRate);
    reset();
}

void EffectsRack::reset() noexcept {
    apState_.fill(0.0f);
    apStateR_.fill(0.0f);
    phaserFeedback_ = phaserFeedbackR_ = 0.0f;
    echoPeak_ = echoPeakBefore_ = 0.0f;
    echoWindowPos_ = 0;
    chorusL_.clear();
    chorusR_.clear();
    echoL_.clear();
    echoR_.clear();
    for (Biquad* b : {&echoLowL_, &echoLowR_, &echoHighL_, &echoHighR_}) b->reset();
}

float EffectsRack::nextPhaserCoefficient(double increment) noexcept {
    // Exponential sweep of the all-pass break frequency.
    const double lfo = 0.5 * (1.0 + std::sin(phaserPhase_));
    phaserPhase_ += increment;
    if (phaserPhase_ > kTwoPi) phaserPhase_ -= kTwoPi;
    const double fc = kPhaserLowHz * std::pow(kPhaserHighHz / kPhaserLowHz, lfo);
    const double t = std::tan(kPi * fc / fs_);
    return static_cast<float>((t - 1.0) / (t + 1.0));
}

namespace {
/** Runs one sample through the six first-order all-pass stages: y = a x + s; s = x - a y. */
inline float allpassChain(std::array<float, 6>& state, float a, float x) noexcept {
    for (float& s : state) {
        const float y = a * x + s;
        s = x - a * y;
        x = y;
    }
    return x;
}
}  // namespace

void EffectsRack::processPhaser(float* mono, int32_t frames) noexcept {
    phaserMix_.setTarget(std::clamp(settings_.phaser, 0.0f, 1.0f));
    if (settings_.phaser <= 0.0f && phaserMix_.value() < 1e-4f) return;
    const double inc = kTwoPi * std::max(0.02f, settings_.phaserRateHz) / fs_;
    for (int32_t n = 0; n < frames; ++n) {
        const float a = nextPhaserCoefficient(inc);
        const float dry = mono[n];
        const float x = allpassChain(apState_, a, dry + kPhaserFeedback * phaserFeedback_);
        phaserFeedback_ = x;
        const float mix = phaserMix_.next();
        mono[n] = (dry + mix * x) / (1.0f + 0.5f * mix);
    }
}

void EffectsRack::processPhaser(float* left, float* right, int32_t frames) noexcept {
    phaserMix_.setTarget(std::clamp(settings_.phaser, 0.0f, 1.0f));
    if (settings_.phaser <= 0.0f && phaserMix_.value() < 1e-4f) return;
    const double inc = kTwoPi * std::max(0.02f, settings_.phaserRateHz) / fs_;
    for (int32_t n = 0; n < frames; ++n) {
        const float a = nextPhaserCoefficient(inc);
        const float dryL = left[n], dryR = right[n];
        const float xL = allpassChain(apState_, a, dryL + kPhaserFeedback * phaserFeedback_);
        const float xR = allpassChain(apStateR_, a, dryR + kPhaserFeedback * phaserFeedbackR_);
        phaserFeedback_ = xL;
        phaserFeedbackR_ = xR;
        const float mix = phaserMix_.next();
        const float norm = 1.0f / (1.0f + 0.5f * mix);
        left[n] = (dryL + mix * xL) * norm;
        right[n] = (dryR + mix * xR) * norm;
    }
}

bool EffectsRack::idle() const noexcept {
    return settings_.phaser <= 0.0f && settings_.chorus <= 0.0f && settings_.delay <= 0.0f &&
           phaserMix_.value() < 1e-4f && chorusMix_.value() < 1e-4f && echoMix_.value() < 1e-4f &&
           echoLevel() < 1e-6f;
}

void EffectsRack::processStereo(float* left, float* right, int32_t frames) noexcept {
    chorusMix_.setTarget(std::clamp(settings_.chorus, 0.0f, 1.0f));
    echoMix_.setTarget(std::clamp(settings_.delay, 0.0f, 1.0f));
    echoTime_.setTarget(static_cast<float>(std::clamp(settings_.delayMs, 20.0f, 990.0f) * 1e-3 * fs_));
    const float feedback = std::clamp(settings_.delayFeedback, 0.0f, 0.9f);
    const double chorusInc = kTwoPi * std::max(0.05f, settings_.chorusRateHz) / fs_;
    const double wowInc = kTwoPi * 0.7 / fs_;
    const float base = static_cast<float>(kChorusBaseMs * 1e-3 * fs_);
    const float depth = static_cast<float>(kChorusDepthMs * 1e-3 * fs_);
    float peak = 0.0f;

    for (int32_t n = 0; n < frames; ++n) {
        float l = left[n], r = right[n];

        // Chorus: one modulated tap per side, LFOs 90 degrees apart.
        const float cm = chorusMix_.next();
        chorusL_.push(l);
        chorusR_.push(r);
        if (cm > 1e-4f) {
            const float dl = base + depth * static_cast<float>(std::sin(chorusPhase_));
            const float drr = base + depth * static_cast<float>(std::cos(chorusPhase_));
            const float wl = chorusToneL_.process(chorusL_.readFractional(dl));
            const float wr = chorusToneR_.process(chorusR_.readFractional(drr));
            l = (l + cm * wl) / (1.0f + 0.4f * cm);
            r = (r + cm * wr) / (1.0f + 0.4f * cm);
        }
        chorusPhase_ += chorusInc;
        if (chorusPhase_ > kTwoPi) chorusPhase_ -= kTwoPi;

        // Tape-style ping-pong delay with filtered, slightly wobbling repeats.
        const float em = echoMix_.next();
        const float time = echoTime_.next() * (1.0f + 0.002f * static_cast<float>(std::sin(wowPhase_)));
        wowPhase_ += wowInc;
        if (wowPhase_ > kTwoPi) wowPhase_ -= kTwoPi;
        const float tapL = echoL_.readFractional(std::max(2.0f, time));
        const float tapR = echoR_.readFractional(std::max(2.0f, time));
        const float fbL = echoHighL_.process(echoLowL_.process(tapR)) * feedback;  // cross feedback
        const float fbR = echoHighR_.process(echoLowR_.process(tapL)) * feedback;
        const float sendL = em * 0.5f * (l + r) + fbL;  // a send: lowering it lets the repeats ring on
        echoL_.push(sendL);
        echoR_.push(fbR);
        // What goes in counts as much as what comes out: a note just sent is not heard for a
        // whole echo time, and must not be taken for silence meanwhile.
        peak = std::max({peak, std::abs(tapL), std::abs(tapR), std::abs(sendL), std::abs(fbR)});
        left[n] = l + tapL;
        right[n] = r + tapR;
    }
    echoPeak_ = std::max(echoPeak_, peak);
    echoWindowPos_ += frames;
    if (echoWindowPos_ >= echoWindow_) {
        echoPeakBefore_ = echoPeak_;
        echoPeak_ = 0.0f;
        echoWindowPos_ = 0;
    }
}

}  // namespace hk

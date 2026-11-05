/**
 * @file EpEffects.cpp
 * @brief Phaser, chorus and tape-delay implementations.
 */
#include "instruments/electric/EpEffects.h"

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

void EpEffects::prepare(double sampleRate) {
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
    reset();
}

void EpEffects::reset() noexcept {
    apState_.fill(0.0f);
    phaserFeedback_ = 0.0f;
    chorusL_.clear();
    chorusR_.clear();
    echoL_.clear();
    echoR_.clear();
    for (Biquad* b : {&echoLowL_, &echoLowR_, &echoHighL_, &echoHighR_}) b->reset();
}

void EpEffects::processPhaser(float* mono, int32_t frames) noexcept {
    phaserMix_.setTarget(std::clamp(settings_.phaser, 0.0f, 1.0f));
    if (settings_.phaser <= 0.0f && phaserMix_.value() < 1e-4f) return;
    const double inc = kTwoPi * std::max(0.02f, settings_.phaserRateHz) / fs_;
    for (int32_t n = 0; n < frames; ++n) {
        // Exponential sweep of the all-pass break frequency.
        const double lfo = 0.5 * (1.0 + std::sin(phaserPhase_));
        phaserPhase_ += inc;
        if (phaserPhase_ > kTwoPi) phaserPhase_ -= kTwoPi;
        const double fc = kPhaserLowHz * std::pow(kPhaserHighHz / kPhaserLowHz, lfo);
        const double t = std::tan(kPi * fc / fs_);
        const auto a = static_cast<float>((t - 1.0) / (t + 1.0));

        const float dry = mono[n];
        float x = dry + kPhaserFeedback * phaserFeedback_;
        for (float& s : apState_) {  // first-order all-pass: y = a x + s; s = x - a y
            const float y = a * x + s;
            s = x - a * y;
            x = y;
        }
        phaserFeedback_ = x;
        const float mix = phaserMix_.next();
        mono[n] = (dry + mix * x) / (1.0f + 0.5f * mix);
    }
}

void EpEffects::processStereo(float* left, float* right, int32_t frames) noexcept {
    chorusMix_.setTarget(std::clamp(settings_.chorus, 0.0f, 1.0f));
    echoMix_.setTarget(std::clamp(settings_.delay, 0.0f, 1.0f));
    echoTime_.setTarget(static_cast<float>(std::clamp(settings_.delayMs, 20.0f, 990.0f) * 1e-3 * fs_));
    const float feedback = std::clamp(settings_.delayFeedback, 0.0f, 0.9f);
    const double chorusInc = kTwoPi * std::max(0.05f, settings_.chorusRateHz) / fs_;
    const double wowInc = kTwoPi * 0.7 / fs_;
    const float base = static_cast<float>(kChorusBaseMs * 1e-3 * fs_);
    const float depth = static_cast<float>(kChorusDepthMs * 1e-3 * fs_);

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
        echoL_.push(0.5f * (l + r) + fbL);
        echoR_.push(fbR);
        left[n] = l + em * tapL;
        right[n] = r + em * tapR;
    }
}

}  // namespace hk

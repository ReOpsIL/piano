/**
 * @file MechanicalNoise.cpp
 * @brief Action noise event synthesis.
 */
#include "fx/MechanicalNoise.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {
/** Converts a decay time constant (s) to a per-sample multiplier. */
float decayPerSample(double tau, double fs) { return static_cast<float>(std::exp(-1.0 / (tau * fs))); }

}  // namespace

void MechanicalNoise::prepare(double sampleRate) {
    fs_ = sampleRate;
    reset();
}

void MechanicalNoise::reset() noexcept {
    for (Event& e : events_) e.active = false;
}

MechanicalNoise::Event& MechanicalNoise::allocate() noexcept {
    Event* oldest = &events_[0];
    for (Event& e : events_) {
        if (!e.active) return e;
        if (e.age > oldest->age) oldest = &e;
    }
    return *oldest;  // steal the oldest (it is nearly finished anyway)
}

void MechanicalNoise::setPan(Event& e, float pan) noexcept {
    const float p = std::clamp(pan, -1.0f, 1.0f);
    e.gainL = std::sqrt(0.5f * (1.0f - p));
    e.gainR = std::sqrt(0.5f * (1.0f + p));
}

float MechanicalNoise::knockStrength(float velocity, float level) noexcept {
    return level * std::pow(std::clamp(velocity, 0.0f, 1.0f), 1.6f) * 0.3f;  // fitted to the Model D (body below f0)
}

void MechanicalNoise::triggerKnock(float pan, float velocity, float level) noexcept {
    if (level <= 0.0f) return;
    Event& e = allocate();
    e = Event{};
    e.active = true;
    e.length = static_cast<int32_t>(0.06 * fs_);
    setPan(e, pan * 0.6f);
    const float amp = knockStrength(velocity, level);
    // Key-bed thump: low damped sine, slightly higher for treble keys.
    e.sineAmp = amp;
    e.sineInc = static_cast<float>(kTwoPi * (95.0 + 45.0 * (pan + 1.0)) / fs_);
    e.sineDecay = decayPerSample(0.012, fs_);
    // Hammer/shank click: short band-limited noise burst.
    e.noiseAmp = amp * 0.7f;
    e.noiseRise = 1.0f / static_cast<float>(0.0004 * fs_);
    e.noiseDecay = decayPerSample(0.0035, fs_);
    e.filter.setBandpass(1400.0 + 600.0 * pan, 0.8, fs_);
}

void MechanicalNoise::triggerDamper(float pan, float level) noexcept {
    if (level <= 0.0f) return;
    Event& e = allocate();
    e = Event{};
    e.active = true;
    e.length = static_cast<int32_t>(0.08 * fs_);
    setPan(e, pan * 0.6f);
    const float amp = level * 0.012f;
    e.sineAmp = amp * 0.5f;
    e.sineInc = static_cast<float>(kTwoPi * 180.0 / fs_);
    e.sineDecay = decayPerSample(0.010, fs_);
    e.noiseAmp = amp;
    e.noiseRise = 1.0f / static_cast<float>(0.004 * fs_);
    e.noiseDecay = decayPerSample(0.015, fs_);
    e.filter.setBandpass(650.0, 0.6, fs_);
}

void MechanicalNoise::triggerPedal(bool down, float level) noexcept {
    if (level <= 0.0f) return;
    Event& e = allocate();
    e = Event{};
    e.active = true;
    e.length = static_cast<int32_t>(0.25 * fs_);
    setPan(e, -0.1f);
    const float amp = level * (down ? 0.05f : 0.03f);
    e.sineAmp = amp;
    e.sineInc = static_cast<float>(kTwoPi * (down ? 52.0 : 68.0) / fs_);
    e.sineDecay = decayPerSample(down ? 0.035 : 0.025, fs_);
    // Dampers lifting off all strings: a soft broadband swish.
    e.noiseAmp = amp * (down ? 0.6f : 0.35f);
    e.noiseRise = 1.0f / static_cast<float>(0.008 * fs_);
    e.noiseDecay = decayPerSample(down ? 0.05 : 0.03, fs_);
    e.filter.setBandpass(down ? 900.0 : 500.0, 0.5, fs_);
}

void MechanicalNoise::process(float* outL, float* outR, float* mono, float* caseL, float* caseR,
                              int32_t frames) noexcept {
    for (Event& e : events_) {
        if (!e.active) continue;
        for (int32_t n = 0; n < frames; ++n) {
            const float thump = e.sineAmp * e.sineEnv * std::sin(e.sinePhase);
            e.sinePhase += e.sineInc;
            e.sineEnv *= e.sineDecay;

            // Linear attack, exponential decay.
            if (e.noiseEnv < 1.0f && e.noiseRise > 0.0f) {
                e.noiseEnv = std::min(1.0f, e.noiseEnv + e.noiseRise);
                if (e.noiseEnv >= 1.0f) e.noiseRise = 0.0f;
            } else {
                e.noiseEnv *= e.noiseDecay;
            }
            const float noise = e.noiseAmp * e.noiseEnv * e.filter.process(rng_.bipolar());

            outL[n] += e.gainL * noise;
            outR[n] += e.gainR * noise;
            caseL[n] += e.gainL * thump;
            caseR[n] += e.gainR * thump;
            mono[n] += thump + noise;
        }
        e.age += frames;
        if (e.age >= e.length) e.active = false;
    }
}

}  // namespace hk

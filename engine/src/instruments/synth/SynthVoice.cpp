/**
 * @file SynthVoice.cpp
 * @brief Band-limited oscillators, the zero-delay filter and the envelopes.
 */
#include "instruments/synth/SynthVoice.h"

#include <algorithm>
#include <cmath>

namespace hk {
namespace {

constexpr float kKillSeconds = 0.008f;
constexpr float kSilence = 1e-4f;
constexpr float kAttackCurveFloor = 0.0005f;
constexpr float kFilterEnvOctaves = 6.0f;
constexpr float kVelocityFilterOctaves = 3.0f;

/** Rate of an exponential approaching its target within `seconds`, reaching about -60 dB. */
inline float expCoefficient(float seconds, float rate) noexcept {
    return std::exp(-6.9f / (std::max(seconds, 0.0005f) * rate));
}

/** Two-sample polynomial correction around a discontinuity at phase 0. */
inline float polyBlep(float t, float dt) noexcept {
    if (t < dt) {
        const float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt) {
        const float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

/** Sine of 2 pi t for t in 0..1, with a cheap parabolic approximation refined once. */
inline float fastSine(float t) noexcept {
    const float x = t < 0.5f ? t : t - 1.0f;  // -0.5 .. 0.5
    const float y = 16.0f * x * (0.5f - std::abs(x));
    return 0.225f * (y * std::abs(y) - y) + y;
}

inline float oscillator(int32_t wave, float t, float dt) noexcept {
    switch (wave) {
        case 0:  // saw
            return 2.0f * t - 1.0f - polyBlep(t, dt);
        case 1: {  // square
            const float half = t + 0.5f >= 1.0f ? t - 0.5f : t + 0.5f;
            return (t < 0.5f ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(half, dt);
        }
        case 2:  // triangle: its slope changes but the wave does not jump, so it barely aliases
            return 4.0f * std::abs(t - 0.5f) - 1.0f;
        default:
            return fastSine(t);
    }
}

inline float wrap(float t) noexcept { return t >= 1.0f ? t - 1.0f : t; }

}  // namespace

void SynthVoice::noteOn(int32_t key, double frequencyHz, float velocity, const SynthSettings& s) noexcept {
    const bool fresh = stage_ == Stage::Off;
    key_ = key;
    frequency_ = frequencyHz;
    velocity_ = velocity;
    velocityGain_ = 0.35f + 0.65f * velocity;
    if (fresh) {
        // Free-running phases: every note of a pad starts differently, as on an analogue synth.
        noiseState_ = 0x9E3779B9u * static_cast<uint32_t>(key + 1) | 1u;
        for (int32_t u = 0; u < kMaxUnison; ++u) {
            const auto seed = static_cast<float>((key * 37 + u * 61) % 97) / 97.0f;
            phase1_[static_cast<size_t>(u)] = seed;
            phase2_[static_cast<size_t>(u)] = wrap(seed + 0.37f);
        }
        subPhase_ = 0.0f;
        lowL_ = bandL_ = lowR_ = bandR_ = 0.0f;
        filterEnv_ = 0.0f;
    }
    (void)s;
    stage_ = Stage::Attack;
}

void SynthVoice::noteOff() noexcept {
    if (stage_ != Stage::Off && stage_ != Stage::Kill) stage_ = Stage::Release;
}

void SynthVoice::kill() noexcept {
    if (stage_ != Stage::Off) stage_ = Stage::Kill;
}

void SynthVoice::render(float* left, float* right, int32_t frames, const SynthSettings& s) noexcept {
    if (stage_ == Stage::Off) return;
    const auto rate = static_cast<float>(fs_);
    const auto nyquistHz = 0.45f * rate;

    // ---- Filter envelope, per block ----------------------------------------------------------
    const float blockRate = rate / static_cast<float>(frames);
    const bool inRelease = releasing();
    if (inRelease) {
        const float c = expCoefficient(s.filterRelease, blockRate);
        filterEnv_ *= c;
    } else if (stage_ == Stage::Attack) {
        filterEnv_ = std::min(1.0f, filterEnv_ + 1.0f / (std::max(s.filterAttack, 0.001f) * blockRate));
    } else {
        const float c = expCoefficient(s.filterDecay, blockRate);
        filterEnv_ = s.filterSustain + (filterEnv_ - s.filterSustain) * c;
    }

    // ---- Filter coefficients ------------------------------------------------------------------
    const float keyOctaves = s.keyTrack * static_cast<float>(key_ - 39) / 12.0f;
    const float octaves = keyOctaves + s.filterEnv * kFilterEnvOctaves * filterEnv_ +
                          s.velocityToFilter * kVelocityFilterOctaves * (velocity_ - 0.5f);
    const float cutoff = std::clamp(s.cutoffHz * s.cutoffRatio * std::pow(2.0f, octaves), 20.0f, nyquistHz);
    const float g = std::tan(static_cast<float>(kPi) * cutoff / rate);
    const float k = 2.0f - 1.95f * std::clamp(s.resonance, 0.0f, 1.0f);
    const float a1 = 1.0f / (1.0f + g * (g + k));
    const float a2 = g * a1;
    const float a3 = g * a2;

    // ---- Oscillator increments ----------------------------------------------------------------
    const int32_t unison = std::clamp(s.unison, 1, kMaxUnison);
    const auto base = static_cast<float>(frequency_ / fs_) * s.pitchRatio;
    const float osc2Ratio = std::pow(2.0f, s.osc2Semitones / 12.0f + s.detuneCents / 1200.0f);
    std::array<float, kMaxUnison> inc1{}, inc2{}, panL{}, panR{};
    for (int32_t u = 0; u < unison; ++u) {
        const float position = unison > 1 ? 2.0f * static_cast<float>(u) / static_cast<float>(unison - 1) - 1.0f : 0.0f;
        const float ratio = std::pow(2.0f, position * 0.5f * s.spreadCents / 1200.0f);
        const auto i = static_cast<size_t>(u);
        inc1[i] = std::min(base * ratio, 0.45f);
        inc2[i] = std::min(base * ratio * osc2Ratio, 0.45f);
        const float angle = (position + 1.0f) * 0.25f * static_cast<float>(kPi);  // equal-power pan
        panL[i] = std::cos(angle);
        panR[i] = std::sin(angle);
    }
    const float unisonGain = 1.0f / std::sqrt(static_cast<float>(unison));
    const float mix2 = std::clamp(s.osc2Mix, 0.0f, 1.0f);
    const float subInc = 0.5f * base;
    const float attackStep = 1.0f / (std::max(s.attack, 0.001f) * rate);
    const float decayCoeff = expCoefficient(s.decay, rate);
    const float releaseCoeff = expCoefficient(s.release, rate);
    const float killCoeff = expCoefficient(kKillSeconds, rate);
    const float gain = velocityGain_ * unisonGain;

    for (int32_t n = 0; n < frames; ++n) {
        float l = 0.0f, r = 0.0f;
        for (int32_t u = 0; u < unison; ++u) {
            const auto i = static_cast<size_t>(u);
            const float a = oscillator(s.wave1, phase1_[i], inc1[i]);
            const float b = mix2 > 0.0f ? oscillator(s.wave2, phase2_[i], inc2[i]) : 0.0f;
            phase1_[i] = wrap(phase1_[i] + inc1[i]);
            phase2_[i] = wrap(phase2_[i] + inc2[i]);
            const float x = (1.0f - 0.5f * mix2) * a + 0.5f * mix2 * b;
            l += x * panL[i];
            r += x * panR[i];
        }
        if (s.sub > 0.0f) {
            const float sub = s.sub * (subPhase_ < 0.5f ? 0.7f : -0.7f);
            subPhase_ = wrap(subPhase_ + subInc);
            l += sub;
            r += sub;
        }
        if (s.noise > 0.0f) {
            noiseState_ ^= noiseState_ << 13;
            noiseState_ ^= noiseState_ >> 17;
            noiseState_ ^= noiseState_ << 5;
            const float noise = s.noise * (static_cast<float>(noiseState_) * 2.328306e-10f - 0.5f);
            l += noise;
            r += noise;
        }

        // Zero-delay state-variable low-pass (Zavalishin's topology-preserving form).
        const float l3 = l - lowL_;
        const float l1 = a1 * bandL_ + a2 * l3;
        const float l2 = lowL_ + a2 * bandL_ + a3 * l3;
        bandL_ = 2.0f * l1 - bandL_;
        lowL_ = 2.0f * l2 - lowL_;
        const float r3 = r - lowR_;
        const float r1 = a1 * bandR_ + a2 * r3;
        const float r2 = lowR_ + a2 * bandR_ + a3 * r3;
        bandR_ = 2.0f * r1 - bandR_;
        lowR_ = 2.0f * r2 - lowR_;

        // ---- Amplifier envelope --------------------------------------------------------------
        switch (stage_) {
            case Stage::Attack:
                amp_ += attackStep;
                if (amp_ >= 1.0f) {
                    amp_ = 1.0f;
                    stage_ = Stage::Decay;
                }
                break;
            case Stage::Decay:
                amp_ = s.sustain + (amp_ - s.sustain) * decayCoeff;
                if (amp_ - s.sustain < kAttackCurveFloor) stage_ = Stage::Sustain;
                break;
            case Stage::Sustain:
                amp_ = s.sustain;
                break;
            case Stage::Release:
                amp_ *= releaseCoeff;
                break;
            case Stage::Kill:
                amp_ *= killCoeff;
                break;
            case Stage::Off:
                break;
        }
        const float output = gain * amp_ * amp_;  // squared: a closer match to how loudness falls
        left[n] += output * l2;
        right[n] += output * r2;
    }
    if (releasing() && amp_ < kSilence) {
        stage_ = Stage::Off;
        amp_ = 0.0f;
    }
    // A note whose sustain is zero has finished once its decay has.
    if (stage_ == Stage::Sustain && s.sustain <= 0.0f) {
        stage_ = Stage::Off;
        amp_ = 0.0f;
    }
}

}  // namespace hk

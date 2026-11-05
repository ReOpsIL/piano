/**
 * @file Ambience.cpp
 * @brief The ambient scenes.
 */
#include "fx/Ambience.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {

constexpr int32_t kSceneRain = 1, kSceneWind = 2, kSceneOcean = 3, kSceneRoom = 4, kSceneVinyl = 5;
constexpr float kOutputGain = 0.35f;
constexpr float kFadeRate = 0.02f;  ///< Per block: a scene change fades over about 50 ms.
constexpr double kHumHz = 50.0;

}  // namespace

void Ambience::prepare(double sampleRate) {
    fs_ = sampleRate;
    toneL_.setCutoff(9000.0, sampleRate);
    toneR_.setCutoff(9000.0, sampleRate);
    hissL_.setCutoff(500.0, sampleRate);
    hissR_.setCutoff(500.0, sampleRate);
}

/** Pink-ish noise: three leaky integrators at spread corners, then a little white. */
float Ambience::noise(size_t channel) noexcept {
    const float white = rng_.bipolar();
    pinkA_[channel] = 0.99765f * pinkA_[channel] + 0.0990460f * white;
    pinkB_[channel] = 0.96300f * pinkB_[channel] + 0.2965164f * white;
    pinkC_[channel] = 0.57000f * pinkC_[channel] + 1.0526913f * white;
    brown_[channel] = std::clamp(0.998f * brown_[channel] + 0.03f * white, -3.0f, 3.0f);
    return 0.11f * (pinkA_[channel] + pinkB_[channel] + pinkC_[channel] + 0.1848f * white);
}

void Ambience::startDrop(float hz, float decaySeconds, float gain, float pan) noexcept {
    Drop& drop = drops_[nextDrop_];
    nextDrop_ = (nextDrop_ + 1) % kDrops;
    const float decay = std::exp(-1.0f / (decaySeconds * static_cast<float>(fs_)));
    const float omega = static_cast<float>(kTwoPi) * hz / static_cast<float>(fs_);
    drop.re = 0.0f;
    drop.im = gain;
    drop.cosine = decay * std::cos(omega);
    drop.sine = decay * std::sin(omega);
    drop.left = std::sqrt(0.5f * (1.0f - pan));
    drop.right = std::sqrt(0.5f * (1.0f + pan));
    drop.active = true;
}

float Ambience::tickDrops(float& right) noexcept {
    float left = 0.0f;
    for (Drop& drop : drops_) {
        if (!drop.active) continue;
        const float re = drop.cosine * drop.re - drop.sine * drop.im;
        drop.im = drop.sine * drop.re + drop.cosine * drop.im;
        drop.re = re;
        left += re * drop.left;
        right += re * drop.right;
        if (std::abs(re) + std::abs(drop.im) < 1e-5f) drop.active = false;
    }
    return left;
}

void Ambience::selectScene(const AmbienceSettings& s) noexcept {
    // Scenes differ too much to crossfade cheaply, so fade out, swap, fade in.
    if (s.scene != scene_) {
        gain_ -= kFadeRate;
        if (gain_ <= 0.0f) {
            gain_ = 0.0f;
            scene_ = s.scene;
            drops_ = {};
            walk_ = walkTarget_ = 0.5f;
        }
    } else {
        const float target = s.scene == 0 ? 0.0f : s.level * s.level;  // level is perceptual
        gain_ += std::clamp(target - gain_, -kFadeRate, kFadeRate);
    }
}

/** Advances the slow random walk by one block; returns its position, 0..1. */
float Ambience::blockMotion(float rate, float amount) noexcept {
    if (rng_.uniform() < rate) walkTarget_ = 0.5f + amount * (static_cast<float>(rng_.uniform()) - 0.5f);
    walk_ += 0.004f * (walkTarget_ - walk_);
    return walk_;
}

void Ambience::process(float* left, float* right, int32_t frames, const AmbienceSettings& s) noexcept {
    selectScene(s);
    if (scene_ == 0 || gain_ <= 0.0f) return;

    const auto rate = static_cast<float>(fs_);
    const float blockSeconds = static_cast<float>(frames) / rate;
    const float motion = std::clamp(s.motion, 0.0f, 1.0f);
    const float cutoff = 9000.0f * std::pow(3.0f, s.tone);
    toneL_.setCutoff(cutoff, fs_);
    toneR_.setCutoff(cutoff, fs_);

    float output = kOutputGain * gain_;
    float lowGain = 0.0f, midGain = 0.0f, bandGain = 0.0f;

    switch (scene_) {
        case kSceneRain: {
            midGain = 0.5f;
            lowGain = 0.15f;
            const float dropsPerSecond = 15.0f + 280.0f * motion * motion;
            const float chance = dropsPerSecond * blockSeconds;
            for (float c = chance; c > 0.0f; c -= 1.0f) {
                if (static_cast<float>(rng_.uniform()) < c) {
                    const float hz = 900.0f + 4200.0f * static_cast<float>(rng_.uniform() * rng_.uniform());
                    const float gain = 0.05f + 0.25f * static_cast<float>(std::pow(rng_.uniform(), 4.0));
                    startDrop(hz, 0.002f + 0.006f * static_cast<float>(rng_.uniform()), gain, rng_.bipolar());
                }
            }
            break;
        }
        case kSceneWind: {
            const float gust = blockMotion(0.01f + 0.05f * motion, 0.3f + 0.7f * motion);
            const float hzA = 180.0f + 900.0f * gust;
            const float hzB = 420.0f + 1500.0f * gust * gust;
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].f = 2.0f * std::sin(static_cast<float>(kPi) * hzA / rate);
                bandA_[c].q = 0.5f;
                bandB_[c].f = 2.0f * std::sin(static_cast<float>(kPi) * hzB / rate);
                bandB_[c].q = 0.35f;
            }
            bandGain = 0.5f + 1.4f * gust;
            break;
        }
        case kSceneOcean: {
            swellPhase_ += swellRate_ * blockSeconds * kTwoPi;
            if (swellPhase_ > kTwoPi) {
                swellPhase_ -= kTwoPi;
                swellRate_ = (0.06 + 0.07 * motion) * (0.7 + 0.6 * rng_.uniform());  // irregular waves
            }
            const auto rise = static_cast<float>(0.5 * (1.0 - std::cos(swellPhase_)));
            const float wash = rise * rise;
            lowGain = 0.25f + 0.55f * wash;
            midGain = 0.06f + 0.75f * wash * wash;
            break;
        }
        case kSceneRoom:
            lowGain = 0.5f;
            midGain = 0.02f;
            break;
        case kSceneVinyl: {
            midGain = 0.05f;
            lowGain = 0.12f;
            const float popsPerSecond = 1.5f + 28.0f * motion * motion;
            if (static_cast<float>(rng_.uniform()) < popsPerSecond * blockSeconds) {
                const float gain = 0.08f + 0.6f * static_cast<float>(std::pow(rng_.uniform(), 6.0));
                startDrop(2500.0f + 5000.0f * static_cast<float>(rng_.uniform()), 0.0003f, gain, rng_.bipolar() * 0.4f);
            }
            break;
        }
        default:
            break;
    }

    const auto humInc = static_cast<double>(kTwoPi * kHumHz / fs_);
    for (int32_t n = 0; n < frames; ++n) {
        const float pinkL = noise(0), pinkR = noise(1);
        float l = midGain * hissL_.process(pinkL) + lowGain * brown_[0];
        float r = midGain * hissR_.process(pinkR) + lowGain * brown_[1];
        if (bandGain > 0.0f) {
            l += bandGain * (bandA_[0].process(pinkL) + 0.6f * bandB_[0].process(pinkL));
            r += bandGain * (bandA_[1].process(pinkR) + 0.6f * bandB_[1].process(pinkR));
        }
        if (scene_ == kSceneRoom) {
            humPhase_ += humInc;
            if (humPhase_ > kTwoPi) humPhase_ -= kTwoPi;
            const float hum = 0.02f * static_cast<float>(std::sin(humPhase_));
            l += hum;
            r += hum;
        }
        float dropRight = 0.0f;
        const float dropLeft = tickDrops(dropRight);
        l += dropLeft;
        r += dropRight;
        left[n] += output * toneL_.process(l);
        right[n] += output * toneR_.process(r);
    }
}

}  // namespace hk

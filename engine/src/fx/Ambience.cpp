/**
 * @file Ambience.cpp
 * @brief Mixes the ambient scenes and places them around the music.
 */
#include "fx/Ambience.h"

#include <algorithm>
#include <cmath>

#include "instruments/Instrument.h"

namespace hk {
namespace {

constexpr float kFarCutoffHz = 900.0f, kNearCutoffHz = 20000.0f;
constexpr float kFarGain = 0.4f;
constexpr float kDuckMaxReduction = 0.875f;  ///< About -18 dB at Duck 1.
constexpr float kDuckSensitivity = 6.0f;     ///< Level at which ducking reaches full depth is 1/6.
constexpr float kDuckRelease = 0.9985f;      ///< Per block: recovers over a couple of seconds.
constexpr float kDuckSmoothing = 0.1f;       ///< Per block: dips within about 10 ms.
constexpr float kWanderDb = 5.0f;            ///< Level wander at Evolve 1.

}  // namespace

void Ambience::prepare(double sampleRate) {
    fs_ = sampleRate;
    first_.prepare(sampleRate, 0xA3B1E7ull);
    second_.prepare(sampleRate, 0x51C0DAull);
    sceneL_.resize(kBlockSize);
    sceneR_.resize(kBlockSize);
}

void Ambience::process(float* left, float* right, int32_t frames, const AmbienceSettings& s,
                       float playingLevel) noexcept {
    if (!active(s)) return;
    const auto count = static_cast<size_t>(frames);
    std::fill_n(sceneL_.data(), count, 0.0f);
    std::fill_n(sceneR_.data(), count, 0.0f);

    // Blend only means something with two scenes; one alone always plays at full level.
    const bool both = s.scene != 0 && s.scene2 != 0;
    const float blend = std::clamp(s.blend, 0.0f, 1.0f);
    const float firstLevel = both ? std::min(1.0f, 2.0f * (1.0f - blend)) : 1.0f;
    const float secondLevel = both ? std::min(1.0f, 2.0f * blend) : 1.0f;
    first_.process(sceneL_.data(), sceneR_.data(), frames, s.scene, s.level * firstLevel, s.tone, s.motion);
    second_.process(sceneL_.data(), sceneR_.data(), frames, s.scene2, s.level * secondLevel, s.tone, s.motion);

    // Distance: air absorbs the highs first, and everything gets quieter.
    const float distance = std::clamp(s.distance, 0.0f, 1.0f);
    if (distance != currentDistance_) {
        currentDistance_ = distance;
        const double cutoff = kNearCutoffHz * std::pow(kFarCutoffHz / kNearCutoffHz, distance);
        airL_.setCutoff(cutoff, fs_);
        airR_.setCutoff(cutoff, fs_);
    }
    if (distance > 0.0f) {
        for (size_t n = 0; n < count; ++n) {
            sceneL_[n] = airL_.process(sceneL_[n]);
            sceneR_[n] = airR_.process(sceneR_[n]);
        }
    }

    // Width, on mid and side.
    if (s.width != 1.0f) {
        for (size_t n = 0; n < count; ++n) {
            const float mid = 0.5f * (sceneL_[n] + sceneR_[n]);
            const float side = 0.5f * (sceneL_[n] - sceneR_[n]) * s.width;
            sceneL_[n] = mid + side;
            sceneR_[n] = mid - side;
        }
    }

    // Duck follows the instruments: down quickly, back slowly.
    duckEnvelope_ = std::max(std::min(1.0f, playingLevel * kDuckSensitivity), duckEnvelope_ * kDuckRelease);
    const float duckTarget = 1.0f - kDuckMaxReduction * std::clamp(s.duck, 0.0f, 1.0f) * duckEnvelope_;
    duckGain_ += kDuckSmoothing * (duckTarget - duckGain_);

    // Evolve: a slow random walk of the level, in decibels.
    if (rng_.uniform() < 0.003) wanderTarget_ = rng_.bipolar();
    wander_ += 0.0015f * (wanderTarget_ - wander_);
    const float wanderGain = std::pow(10.0f, s.evolve * kWanderDb * wander_ / 20.0f);

    const float gain = duckGain_ * wanderGain * (1.0f + (kFarGain - 1.0f) * distance);
    const float start = gain_ < 0.0f ? gain : gain_;
    const float step = (gain - start) / static_cast<float>(frames);
    for (int32_t n = 0; n < frames; ++n) {
        const float g = start + step * static_cast<float>(n + 1);
        left[n] += g * sceneL_[static_cast<size_t>(n)];
        right[n] += g * sceneR_[static_cast<size_t>(n)];
    }
    gain_ = gain;
}

}  // namespace hk

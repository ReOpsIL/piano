/**
 * @file Ambience.cpp
 * @brief Mixes the ambient scenes and places them around the music.
 */
#include "fx/Ambience.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"
#include "instruments/Instrument.h"

namespace hk {
namespace {

constexpr float kFarCutoffHz = 900.0f, kNearCutoffHz = 20000.0f;
constexpr float kFarGain = 0.4f;
constexpr float kDuckMaxReduction = 0.875f;  ///< About -18 dB at Duck 1.
constexpr float kDuckSensitivity = 6.0f;     ///< Level at which ducking reaches full depth is 1/6.
// The "per block" rates are for a 64-frame block at kAmbienceTunedRate; prepare() converts them.
constexpr float kDuckRelease = 0.9985f;      ///< Per block: recovers over a couple of seconds.
constexpr float kDuckSmoothing = 0.1f;       ///< Per block: dips within about 10 ms.
constexpr double kWanderChance = 0.003;      ///< Per block: a new level to wander to every half second or so.
constexpr float kWanderStep = 0.0015f;       ///< Per block: takes about a second to get there.
constexpr float kWanderDb = 5.0f;            ///< Level wander at Evolve 1.
constexpr float kLowCutOffHz = 21.0f;        ///< At the bottom of the control, the filter is out.
constexpr double kDriftHz = 0.06;            ///< About 16 seconds from side to side and back.
constexpr float kFollowRise = 0.0015f;       ///< Per block: comes in over about a second.
constexpr float kFollowFall = 0.9996f;       ///< Per block: fades over several seconds.

}  // namespace

void Ambience::prepare(double sampleRate) {
    fs_ = sampleRate;
    // Keep each rate's time in seconds whatever the sample rate (see kAmbienceTunedRate).
    const double ratio = kAmbienceTunedRate / sampleRate;
    const auto blockRatio = static_cast<float>(ratio);
    duckRelease_ = rescaleDecay(kDuckRelease, blockRatio);
    duckSmoothing_ = rescaleStep(kDuckSmoothing, blockRatio);
    wanderChance_ = kWanderChance * ratio;
    wanderStep_ = rescaleStep(kWanderStep, blockRatio);
    followRise_ = kFollowRise * blockRatio;
    followFall_ = rescaleDecay(kFollowFall, blockRatio);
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
    // Bells stay in the register they were tuned for: the key moves at most a tritone.
    const auto semitones = static_cast<float>(s.key <= 6 ? s.key : s.key - 12);
    first_.process(sceneL_.data(), sceneR_.data(), frames, s.scene, s.level * firstLevel, s.tone, s.motion, s.detail,
                   semitones);
    second_.process(sceneL_.data(), sceneR_.data(), frames, s.scene2, s.level * secondLevel, s.tone, s.motion,
                    s.detail, semitones);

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

    // Low Cut keeps a scene's rumble off the left hand.
    if (s.lowCutHz > kLowCutOffHz) {
        if (s.lowCutHz != currentLowCut_) {
            currentLowCut_ = s.lowCutHz;
            for (DcBlocker& filter : lowCutL_) filter.setCutoff(s.lowCutHz, fs_);
            for (DcBlocker& filter : lowCutR_) filter.setCutoff(s.lowCutHz, fs_);
        }
        for (size_t n = 0; n < count; ++n) {
            sceneL_[n] = lowCutL_[1].process(lowCutL_[0].process(sceneL_[n]));
            sceneR_[n] = lowCutR_[1].process(lowCutR_[0].process(sceneR_[n]));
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
    duckEnvelope_ = std::max(std::min(1.0f, playingLevel * kDuckSensitivity), duckEnvelope_ * duckRelease_);
    const float duckTarget = 1.0f - kDuckMaxReduction * std::clamp(s.duck, 0.0f, 1.0f) * duckEnvelope_;
    duckGain_ += duckSmoothing_ * (duckTarget - duckGain_);

    // Evolve: a slow random walk of the level, in decibels.
    if (rng_.uniform() < wanderChance_) wanderTarget_ = rng_.bipolar();
    wander_ += wanderStep_ * (wanderTarget_ - wander_);
    const float wanderGain = std::pow(10.0f, s.evolve * kWanderDb * wander_ / 20.0f);

    // Swell: a slow breath. Its top is the set level, so turning it up only takes away.
    const double blockSeconds = static_cast<double>(frames) / fs_;
    swellPhase_ += kTwoPi * blockSeconds / std::max(0.1f, s.swellSeconds);
    if (swellPhase_ > kTwoPi) swellPhase_ -= kTwoPi;
    const float breath = 0.5f * (1.0f + static_cast<float>(std::cos(swellPhase_)));
    const float swellGain = 1.0f - std::clamp(s.swell, 0.0f, 1.0f) * (1.0f - breath);

    // Follow: the scene comes up with the playing, and stays a while after it.
    const bool played = playingLevel * kDuckSensitivity > 0.5f;
    followEnvelope_ = played ? std::min(1.0f, followEnvelope_ + followRise_) : followEnvelope_ * followFall_;
    const float follow = std::clamp(s.follow, 0.0f, 1.0f);
    const float followGain = 1.0f - follow * (1.0f - followEnvelope_);

    const float gain = duckGain_ * wanderGain * swellGain * followGain * (1.0f + (kFarGain - 1.0f) * distance);
    const float start = gain_ < 0.0f ? gain : gain_;
    const float step = (gain - start) / static_cast<float>(frames);

    // Drift pans the whole scene. At rest it costs nothing and changes nothing.
    driftPhase_ += kTwoPi * kDriftHz * blockSeconds;
    if (driftPhase_ > kTwoPi) driftPhase_ -= kTwoPi;
    const float pan = std::clamp(s.drift, 0.0f, 1.0f) * static_cast<float>(std::sin(driftPhase_));
    const float panStep = (pan - pan_) / static_cast<float>(frames);
    for (int32_t n = 0; n < frames; ++n) {
        const float g = start + step * static_cast<float>(n + 1);
        const float p = pan_ + panStep * static_cast<float>(n + 1);
        left[n] += g * std::min(1.0f, 1.0f - p) * sceneL_[static_cast<size_t>(n)];
        right[n] += g * std::min(1.0f, 1.0f + p) * sceneR_[static_cast<size_t>(n)];
    }
    gain_ = gain;
    pan_ = pan;
}

}  // namespace hk

/**
 * @file Microphone.cpp
 * @brief Air loss, width, the floor bounce and the left-right tilt.
 */
#include "fx/Microphone.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {
constexpr double kAirHz = 3000.0;
constexpr double kCloseAirDb = 5.0, kFarAirDb = -9.0;
constexpr double kTiltHz = 500.0, kTiltDb = 3.0;
constexpr float kCloseWidth = 1.25f, kFarWidth = 0.55f;
constexpr float kFarGainDb = -3.0f;     ///< Keeps the level from jumping as the mic moves.
constexpr float kBounceLevel = 0.3f;
constexpr float kBounceMaxMs = 32.0f;
constexpr float kAnglePan = 0.25f;
}  // namespace

void Microphone::prepare(double sampleRate) {
    fs_ = sampleRate;
    const auto frames = static_cast<size_t>(kBounceMaxMs * 0.001 * sampleRate) + 8;
    bounceL_.allocate(frames);
    bounceR_.allocate(frames);
    reset();
}

void Microphone::reset() noexcept {
    shelfL_.reset();
    shelfR_.reset();
    tiltL_.reset();
    tiltR_.reset();
    bounceL_.clear();
    bounceR_.clear();
}

void Microphone::setPosition(float distance, float angle) noexcept {
    if (distance == distance_ && angle == angle_) return;
    distance_ = distance;
    angle_ = angle;
    active_ = distance != 0.0f || angle != 0.0f;
    if (!active_) {
        reset();
        return;
    }
    const float far = std::max(0.0f, distance);
    const float close = std::max(0.0f, -distance);
    const double air = kCloseAirDb * close + kFarAirDb * far;
    shelfL_.setHighShelf(kAirHz, air, fs_);
    shelfR_.setHighShelf(kAirHz, air, fs_);
    tiltL_.setLowShelf(kTiltHz, kTiltDb * -angle, fs_);
    tiltR_.setLowShelf(kTiltHz, kTiltDb * -angle, fs_);
    width_ = 1.0f + (kCloseWidth - 1.0f) * close + (kFarWidth - 1.0f) * far;
    gain_ = dbToGain(kFarGainDb * far);
    bounce_ = kBounceLevel * far;
    bounceFrames_ = std::max<size_t>(1, static_cast<size_t>(kBounceMaxMs * 0.001f * far * static_cast<float>(fs_)));
    panL_ = 1.0f - kAnglePan * angle;
    panR_ = 1.0f + kAnglePan * angle;
}

void Microphone::process(float* left, float* right, int32_t frames) noexcept {
    if (!active_) return;
    for (int32_t n = 0; n < frames; ++n) {
        const float l = tiltL_.process(shelfL_.process(left[n]));
        const float r = tiltR_.process(shelfR_.process(right[n]));
        const float mid = 0.5f * (l + r);
        const float side = 0.5f * (l - r) * width_;
        const float dryL = mid + side, dryR = mid - side;
        const float wetL = bounceL_.read(bounceFrames_), wetR = bounceR_.read(bounceFrames_);
        bounceL_.push(dryL);
        bounceR_.push(dryR);
        // The bounce crosses over, so it widens what the distance narrowed.
        left[n] = gain_ * panL_ * (dryL + bounce_ * wetR);
        right[n] = gain_ * panR_ * (dryR + bounce_ * wetL);
    }
}

}  // namespace hk

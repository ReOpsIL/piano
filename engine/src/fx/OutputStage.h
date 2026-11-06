/**
 * @file OutputStage.h
 * @brief Final stereo processing: DC block, tilt EQ, width, volume and a safety limiter.
 */
#pragma once

#include <cstdint>

#include "dsp/Filters.h"

namespace hk {

struct OutputSettings {
    float toneDb = 0.0f;   ///< Tilt: + brightens (high shelf up, low shelf down), - darkens.
    float width = 1.0f;    ///< Stereo width multiplier for the side signal (applied on M/S).
    float volumeDb = 0.0f;
    float eqLowDb = 0.0f;   ///< Master EQ: low shelf.
    float eqMidDb = 0.0f;   ///< Master EQ: mid band.
    float eqHighDb = 0.0f;  ///< Master EQ: high shelf.
    float compressor = 0.0f;  ///< 0 (off) ... 1.
    float tape = 0.0f;        ///< 0 (off) ... 1.
};

class OutputStage {
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    /** Updates settings (audio thread, once per block); EQ is redesigned only on change. */
    void setSettings(const OutputSettings& s) noexcept;

    /** Processes a stereo block in place. */
    void process(float* left, float* right, int32_t frames) noexcept;

    /** Current limiter gain reduction (linear, 1 = none). */
    float limiterGain() const noexcept { return limiterGain_; }

private:
    double fs_ = 48000.0;
    float currentToneDb_ = 1e9f;
    DcBlocker dcL_, dcR_;
    Biquad lowL_, lowR_, highL_, highR_;
    Biquad eqLowL_, eqLowR_, eqMidL_, eqMidR_, eqHighL_, eqHighR_;
    float currentEqLow_ = 0.0f, currentEqMid_ = 0.0f, currentEqHigh_ = 0.0f;
    bool eqActive_ = false;  ///< False at flat, which leaves the signal exactly as it was.
    SmoothedValue volume_;
    SmoothedValue width_;
    float compressor_ = 0.0f, tape_ = 0.0f;
    float compressorEnvelope_ = 0.0f, compressorAttack_ = 0.0f, compressorRelease_ = 0.0f;
    float tapeLowL_ = 0.0f, tapeLowR_ = 0.0f, tapeCoefficient_ = 0.0f;
    float limiterGain_ = 1.0f;
    float limiterRelease_ = 0.9995f;
    bool first_ = true;  ///< Snap (rather than glide) to the first settings received.
};

}  // namespace hk

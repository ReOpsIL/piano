/**
 * @file Binaural.h
 * @brief A binaural beat: a soft tone in each ear, a few hertz apart.
 *
 * Each ear hears one steady sine. The brain, given two tones that differ by a few hertz, hears a
 * slow beating between them that is in neither ear alone (it needs headphones). The difference is
 * the beat: about 2 Hz is called delta, 6 Hz theta and 10 Hz alpha. The carrier is home, low in the
 * third octave, so the tone belongs to the music rather than sitting under it.
 *
 * It is added after the room and before the output stage: reverb would blur the two ears into each
 * other. Level, carrier and beat all glide, so starting, stopping and a new key never click.
 */
#pragma once

#include <cmath>
#include <cstdint>

#include "dsp/MathUtil.h"

namespace hk {

class BinauralBeat {
public:
    void prepare(double sampleRate) noexcept {
        fs_ = sampleRate;
        // About a second and a half to arrive, for the level and the pitches alike.
        glide_ = 1.0f - std::exp(-1.0f / (1.5f * static_cast<float>(sampleRate)));
    }

    /**
     * Adds the pair to a stereo block.
     * @param level  Peak of each sine; 0 fades it out.
     */
    void process(float* left, float* right, int32_t frames, float carrierHz, float beatHz, float level) noexcept {
        if (level <= 0.0f && gain_ < 1e-6f) {
            gain_ = 0.0f;
            return;
        }
        if (carrier_ <= 0.0f) carrier_ = carrierHz;
        // A beat of 0 is a fade out: it keeps beating as it goes.
        if (beatHz > 0.0f) {
            if (beat_ <= 0.0f) beat_ = beatHz;
            beatTarget_ = beatHz;
        }
        const double step = kTwoPi / fs_;
        for (int32_t n = 0; n < frames; ++n) {
            gain_ += (level - gain_) * glide_;
            carrier_ += (carrierHz - carrier_) * glide_;
            beat_ += (beatTarget_ - beat_) * glide_;
            phaseL_ += step * static_cast<double>(carrier_);
            phaseR_ += step * static_cast<double>(carrier_ + beat_);
            if (phaseL_ > kTwoPi) phaseL_ -= kTwoPi;
            if (phaseR_ > kTwoPi) phaseR_ -= kTwoPi;
            left[n] += gain_ * static_cast<float>(std::sin(phaseL_));
            right[n] += gain_ * static_cast<float>(std::sin(phaseR_));
        }
    }

private:
    double fs_ = 48000.0;
    double phaseL_ = 0.0, phaseR_ = 0.0;
    float glide_ = 1e-5f;
    float gain_ = 0.0f, carrier_ = 0.0f, beat_ = 0.0f, beatTarget_ = 0.0f;
};

}  // namespace hk

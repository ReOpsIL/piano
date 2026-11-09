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
        pitchGlide_ = -std::expm1(-1.0 / (1.5 * sampleRate));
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
        if (carrier_ <= 0.0) carrier_ = carrierHz;
        // A beat of 0 is a fade out: it keeps beating as it goes.
        if (beatHz > 0.0f) {
            if (beat_ <= 0.0) beat_ = beatHz;
            beatTarget_ = beatHz;
        }
        const double step = kTwoPi / fs_;
        const auto carrierTarget = static_cast<double>(carrierHz);
        const auto beatTarget = static_cast<double>(beatTarget_);
        for (int32_t n = 0; n < frames; ++n) {
            gain_ += (level - gain_) * glide_;
            carrier_ += (carrierTarget - carrier_) * pitchGlide_;
            beat_ += (beatTarget - beat_) * pitchGlide_;
            phaseL_ += step * carrier_;
            // The right ear's pitch is rounded to single precision as it always was, so a steady
            // tone is the same to the last bit.
            phaseR_ += step * static_cast<double>(static_cast<float>(carrier_) + static_cast<float>(beat_));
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
    /**
     * The pitches glide in double precision. One step of the glide is a few millionths of the
     * distance left, and in single precision that step is lost to rounding while the tone is still
     * half a hertz from a new key at 48 kHz, and two hertz at 192 kHz: it stopped there, out of tune
     * with the music. The level has no such trouble at the sizes it takes, and stays as it was.
     */
    double pitchGlide_ = 1e-5;
    double carrier_ = 0.0, beat_ = 0.0;
    float gain_ = 0.0f, beatTarget_ = 0.0f;
};

}  // namespace hk

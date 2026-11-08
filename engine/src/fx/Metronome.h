/**
 * @file Metronome.h
 * @brief The practice click: a short tone on every beat, higher on the first of the bar.
 *
 * A wood-block-like click is a sine burst that dies away in a few milliseconds: short enough to
 * mark a time precisely, and pitched (1.6 kHz, 2.4 kHz on the bar) so it cuts through a piano
 * without being loud. It is added to the output after the take is captured, so a recording never
 * holds it, and it starts at the exact sample of its beat within a block.
 */
#pragma once

#include <cmath>
#include <cstdint>

#include "dsp/MathUtil.h"

namespace hk {

class Metronome {
public:
    /** Peak of a click at full level, about -14 dBFS. */
    static constexpr float kPeak = 0.2f;

    void prepare(double sampleRate) noexcept {
        fs_ = sampleRate;
        // About 6 ms to fall by 1/e: a click, not a beep.
        decay_ = std::exp(-1.0f / (0.006f * static_cast<float>(sampleRate)));
        attack_ = static_cast<int32_t>(0.0005 * sampleRate);  // half a millisecond, so it does not tick
    }

    /** Starts a click `offset` frames into the next block. */
    void trigger(int32_t offset, bool accent) noexcept {
        pending_ = offset;
        pendingAccent_ = accent;
    }

    /** Adds the clicks to a stereo block, at `level` 0..1. */
    void process(float* left, float* right, int32_t frames, float level) noexcept {
        if (pending_ < 0 && env_ < 1e-5f) return;
        for (int32_t n = 0; n < frames; ++n) {
            if (n == pending_) {
                pending_ = -1;
                env_ = 1.0f;
                age_ = 0;
                phase_ = 0.0;
                increment_ = kTwoPi * (pendingAccent_ ? 2400.0 : 1600.0) / fs_;
                gain_ = (pendingAccent_ ? 1.0f : 0.6f) * kPeak * level;
            }
            if (env_ < 1e-5f) continue;
            const float rise = age_ < attack_ ? static_cast<float>(age_) / static_cast<float>(attack_) : 1.0f;
            const float x = gain_ * env_ * rise * static_cast<float>(std::sin(phase_));
            left[n] += x;
            right[n] += x;
            phase_ += increment_;
            if (age_ >= attack_) env_ *= decay_;
            ++age_;
        }
        pending_ = -1;
    }

private:
    double fs_ = 48000.0, phase_ = 0.0, increment_ = 0.0;
    float decay_ = 0.99f, env_ = 0.0f, gain_ = 0.0f;
    int32_t attack_ = 24, age_ = 0, pending_ = -1;
    bool pendingAccent_ = false;
};

}  // namespace hk

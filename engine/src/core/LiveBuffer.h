/**
 * @file LiveBuffer.h
 * @brief The last few seconds of what the other parts played, for Particles to read.
 *
 * The Engine writes it after every part has rendered, and Particles reads it while parts render,
 * so the two never overlap even with parts on different cores. Freezing just stops the writing.
 * The buffer is allocated once and never moves.
 */
#pragma once

#include <cstdint>
#include <vector>

namespace hk {

struct LiveBuffer {
    static constexpr uint32_t kFrames = 1u << 18;  ///< 5.5 s at 48 kHz.
    static constexpr uint32_t kMask = kFrames - 1;

    LiveBuffer() : samples(kFrames, 0.0f) {}

    void write(const float* left, const float* right, int32_t frames) noexcept {
        for (int32_t n = 0; n < frames; ++n) {
            samples[position & kMask] = 0.5f * (left[n] + right[n]);
            ++position;
        }
    }

    /** Linear interpolation, with `at` in frames from the start of time. */
    float read(double at) const noexcept {
        const auto index = static_cast<uint64_t>(at);
        const auto fraction = static_cast<float>(at - static_cast<double>(index));
        const float a = samples[static_cast<uint32_t>(index) & kMask];
        const float b = samples[static_cast<uint32_t>(index + 1) & kMask];
        return a + fraction * (b - a);
    }

    std::vector<float> samples;
    uint64_t position = 0;
    bool fed = false;  ///< Another part is playing into it. Set before the parts render.
};

}  // namespace hk

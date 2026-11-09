/**
 * @file LiveBuffer.h
 * @brief The last few seconds of what the other parts played, for Particles to read.
 *
 * The Engine writes it after every part has rendered, and Particles reads it while parts render,
 * so the two never overlap even with parts on different cores. Freezing just stops the writing.
 * The buffer is allocated once and never moves. It holds the same stretch of time at every sample
 * rate: a fixed number of frames would shrink to a quarter of it at 192 kHz, and a cloud reading
 * further back than that would wrap round to the newest sound and play across the write head.
 */
#pragma once

#include <bit>
#include <cstdint>
#include <vector>

namespace hk {

struct LiveBuffer {
    static constexpr double kSeconds = 5.46;  ///< At least this much is kept: 2^18 frames at 48 kHz.

    explicit LiveBuffer(double sampleRate = 48000.0)
        : frames(std::bit_ceil(static_cast<uint32_t>(kSeconds * sampleRate))), mask(frames - 1), samples(frames, 0.0f) {}

    void write(const float* left, const float* right, int32_t count) noexcept {
        for (int32_t n = 0; n < count; ++n) {
            samples[position & mask] = 0.5f * (left[n] + right[n]);
            ++position;
        }
    }

    /** Linear interpolation, with `at` in frames from the start of time. */
    float read(double at) const noexcept {
        const auto index = static_cast<uint64_t>(at);
        const auto fraction = static_cast<float>(at - static_cast<double>(index));
        const float a = samples[static_cast<uint32_t>(index) & mask];
        const float b = samples[static_cast<uint32_t>(index + 1) & mask];
        return a + fraction * (b - a);
    }

    uint32_t frames;  ///< A power of two, so a position wraps with `mask`.
    uint32_t mask;
    std::vector<float> samples;
    uint64_t position = 0;
    bool fed = false;  ///< Another part is playing into it. Set before the parts render.
};

}  // namespace hk

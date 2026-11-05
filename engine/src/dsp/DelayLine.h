/**
 * @file DelayLine.h
 * @brief Power-of-two circular delay line with integer and fractional reads.
 */
#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

namespace hk {

class DelayLine {
public:
    /** Allocates room for at least `maxDelay` samples of delay. Not real-time safe. */
    void allocate(size_t maxDelay) {
        size_t size = 1;
        while (size < maxDelay + 2) size <<= 1;
        buffer_.assign(size, 0.0f);
        mask_ = size - 1;
        write_ = 0;
    }

    void clear() noexcept { std::fill(buffer_.begin(), buffer_.end(), 0.0f); }

    /** Pushes one sample (call once per sample, after reading). */
    void push(float x) noexcept {
        buffer_[write_] = x;
        write_ = (write_ + 1) & mask_;
    }

    /** Sample written `delay` pushes ago (delay >= 1). */
    float read(size_t delay) const noexcept { return buffer_[(write_ - delay) & mask_]; }

    /** Linearly interpolated read at a fractional delay >= 1. */
    float readFractional(float delay) const noexcept {
        const float fl = std::floor(delay);
        const size_t d = static_cast<size_t>(fl);
        const float frac = delay - fl;
        const float a = read(d);
        const float b = read(d + 1);
        return a + (b - a) * frac;
    }

    size_t capacity() const noexcept { return mask_; }

private:
    std::vector<float> buffer_{0.0f, 0.0f};
    size_t mask_ = 1;
    size_t write_ = 0;
};

}  // namespace hk

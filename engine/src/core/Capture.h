/**
 * @file Capture.h
 * @brief Records the final output and the performance, from the audio thread, without blocking.
 *
 * The audio thread must never touch a disk, so a take goes through two single-producer,
 * single-consumer rings: interleaved stereo samples and timestamped MIDI messages. A reader on
 * another thread drains them and does the writing. If it falls behind, the audio thread drops data
 * and counts it rather than waiting, so a recording can never disturb the sound; the host can then
 * warn that the take has a gap.
 */
#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace hk {

/** One MIDI message, stamped with its frame in the take. */
struct TimedMidi {
    uint32_t frame = 0;
    uint8_t status = 0, data1 = 0, data2 = 0;
};

/**
 * Bounded single-producer, single-consumer ring. Allocate before use. write() takes all of `count`
 * or nothing, so stereo frames and messages never tear.
 */
template <typename T>
class SpscRing {
public:
    void allocate(size_t capacity) {
        buffer_.assign(capacity, T{});
        mask_ = capacity - 1;
        read_.store(0, std::memory_order_relaxed);
        write_.store(0, std::memory_order_relaxed);
    }

    /** Producer. Returns false, writing nothing, if there is no room. */
    bool write(const T* items, size_t count) noexcept {
        const size_t w = write_.load(std::memory_order_relaxed);
        const size_t r = read_.load(std::memory_order_acquire);
        if (buffer_.size() - (w - r) < count) return false;
        for (size_t i = 0; i < count; ++i) buffer_[(w + i) & mask_] = items[i];
        write_.store(w + count, std::memory_order_release);
        return true;
    }

    /** Consumer. Returns the number of items copied, at most `maximum`. */
    size_t read(T* out, size_t maximum) noexcept {
        const size_t r = read_.load(std::memory_order_relaxed);
        const size_t w = write_.load(std::memory_order_acquire);
        const size_t count = std::min(maximum, w - r);
        for (size_t i = 0; i < count; ++i) out[i] = buffer_[(r + i) & mask_];
        read_.store(r + count, std::memory_order_release);
        return count;
    }

    /** Consumer: discards everything written so far. */
    void discard() noexcept { read_.store(write_.load(std::memory_order_acquire), std::memory_order_release); }

private:
    std::vector<T> buffer_;
    size_t mask_ = 0;
    std::atomic<size_t> read_{0}, write_{0};
};

class Capture {
public:
    /** Starts a take. Allocates on first use, so call it off the audio thread. */
    void start();
    void stop() noexcept { active_.store(false, std::memory_order_release); }
    bool active() const noexcept { return active_.load(std::memory_order_acquire); }

    // ---- Audio thread ------------------------------------------------------------------------
    /** Begins a block; returns true while recording. */
    bool beginBlock() noexcept;
    void addMidi(uint8_t status, uint8_t data1, uint8_t data2) noexcept;
    /** Adds one block of output and advances the take's clock. */
    void addAudio(const float* left, const float* right, int32_t frames) noexcept;

    // ---- Reader ------------------------------------------------------------------------------
    /** Copies up to `maximum` stereo frames. */
    int32_t readAudio(float* left, float* right, int32_t maximum) noexcept;
    int32_t readMidi(TimedMidi* out, int32_t maximum) noexcept;

    uint32_t framesRecorded() const noexcept { return frame_.load(std::memory_order_relaxed); }
    uint32_t droppedFrames() const noexcept { return droppedFrames_.load(std::memory_order_relaxed); }
    uint32_t droppedMessages() const noexcept { return droppedMessages_.load(std::memory_order_relaxed); }

private:
    SpscRing<float> audio_;  ///< Interleaved L, R.
    SpscRing<TimedMidi> midi_;
    std::atomic<bool> active_{false}, restart_{false};
    std::atomic<uint32_t> frame_{0}, droppedFrames_{0}, droppedMessages_{0};
    bool recording_ = false;  ///< Audio thread's view for this block.
    bool audioAllocated_ = false;
};

}  // namespace hk

/**
 * @file Capture.cpp
 * @brief Take recording: ring sizes and the audio-thread side.
 */
#include "core/Capture.h"

#include <algorithm>
#include <array>

#include "instruments/Instrument.h"

namespace hk {
namespace {
/** About 20 seconds of stereo at 48 kHz, far more than a reader polling several times a second needs. */
constexpr size_t kAudioRingSamples = size_t{1} << 21;
constexpr size_t kMidiRingMessages = size_t{1} << 15;
}  // namespace

void Capture::start() {
    if (active()) return;
    if (audioAllocated_ == false) {
        audio_.allocate(kAudioRingSamples);
        midi_.allocate(kMidiRingMessages);
        audioAllocated_ = true;
    }
    audio_.discard();
    TimedMidi stale;
    while (midi_.read(&stale, 1) > 0) {
    }
    droppedFrames_.store(0, std::memory_order_relaxed);
    droppedMessages_.store(0, std::memory_order_relaxed);
    frame_.store(0, std::memory_order_relaxed);
    restart_.store(true, std::memory_order_release);
    active_.store(true, std::memory_order_release);
}

bool Capture::beginBlock() noexcept {
    recording_ = active_.load(std::memory_order_acquire);
    if (recording_ && restart_.exchange(false, std::memory_order_acq_rel)) {
        frame_.store(0, std::memory_order_relaxed);
    }
    return recording_;
}

void Capture::addMidi(uint8_t status, uint8_t data1, uint8_t data2) noexcept {
    if (!recording_) return;
    const TimedMidi message{frame_.load(std::memory_order_relaxed), status, data1, data2};
    if (!midi_.write(&message, 1)) droppedMessages_.fetch_add(1, std::memory_order_relaxed);
}

void Capture::addAudio(const float* left, const float* right, int32_t frames) noexcept {
    if (!recording_) return;
    std::array<float, 2 * kBlockSize> interleaved;
    const int32_t count = std::min(frames, kBlockSize);
    for (int32_t n = 0; n < count; ++n) {
        interleaved[static_cast<size_t>(2 * n)] = left[n];
        interleaved[static_cast<size_t>(2 * n + 1)] = right[n];
    }
    if (!audio_.write(interleaved.data(), static_cast<size_t>(2 * count))) {
        droppedFrames_.fetch_add(static_cast<uint32_t>(count), std::memory_order_relaxed);
    }
    frame_.fetch_add(static_cast<uint32_t>(count), std::memory_order_relaxed);
}

int32_t Capture::readAudio(float* left, float* right, int32_t maximum) noexcept {
    int32_t done = 0;
    std::array<float, 2048> chunk;
    while (done < maximum) {
        const auto wanted = std::min(chunk.size(), static_cast<size_t>(maximum - done) * 2);
        const size_t got = audio_.read(chunk.data(), wanted);
        for (size_t i = 0; i + 1 < got; i += 2, ++done) {
            left[done] = chunk[i];
            right[done] = chunk[i + 1];
        }
        if (got < wanted) break;
    }
    return done;
}

int32_t Capture::readMidi(TimedMidi* out, int32_t maximum) noexcept {
    return static_cast<int32_t>(midi_.read(out, static_cast<size_t>(std::max(maximum, 0))));
}

}  // namespace hk

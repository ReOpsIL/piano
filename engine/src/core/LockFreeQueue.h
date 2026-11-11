/**
 * @file LockFreeQueue.h
 * @brief Bounded lock-free queues used to talk to the audio thread.
 *
 * MpmcQueue is Dmitry Vyukov's bounded MPMC queue: every slot carries a
 * sequence number, producers/consumers claim positions with a CAS and never
 * block. The engine uses it for performance events (UI thread, MIDI thread
 * -> audio thread) and for retiring objects (audio thread -> worker).
 * push() simply fails when the queue is full, it never waits.
 */
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace hk {

template <typename T, size_t Capacity>
class MpmcQueue {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

public:
    MpmcQueue() noexcept {
        for (size_t i = 0; i < Capacity; ++i) cells_[i].sequence.store(i, std::memory_order_relaxed);
    }

    /** Enqueues a copy of `value`. Returns false if the queue is full. */
    bool push(const T& value) noexcept {
        size_t pos = enqueuePos_.load(std::memory_order_relaxed);
        for (;;) {
            Cell& cell = cells_[pos & (Capacity - 1)];
            const size_t seq = cell.sequence.load(std::memory_order_acquire);
            const auto diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos);
            if (diff == 0) {
                if (enqueuePos_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                    cell.value = value;
                    cell.sequence.store(pos + 1, std::memory_order_release);
                    return true;
                }
            } else if (diff < 0) {
                return false;  // full
            } else {
                pos = enqueuePos_.load(std::memory_order_relaxed);
            }
        }
    }

    /** Dequeues into `out`. Returns false if the queue is empty. */
    bool pop(T& out) noexcept {
        size_t pos = dequeuePos_.load(std::memory_order_relaxed);
        for (;;) {
            Cell& cell = cells_[pos & (Capacity - 1)];
            const size_t seq = cell.sequence.load(std::memory_order_acquire);
            const auto diff = static_cast<intptr_t>(seq) - static_cast<intptr_t>(pos + 1);
            if (diff == 0) {
                if (dequeuePos_.compare_exchange_weak(pos, pos + 1, std::memory_order_relaxed)) {
                    out = cell.value;
                    cell.sequence.store(pos + Capacity, std::memory_order_release);
                    return true;
                }
            } else if (diff < 0) {
                return false;  // empty
            } else {
                pos = dequeuePos_.load(std::memory_order_relaxed);
            }
        }
    }

    /** Approximate free space (exact when called by the only producer with no concurrent pushes). */
    size_t freeSpace() const noexcept {
        const size_t used = enqueuePos_.load(std::memory_order_acquire) - dequeuePos_.load(std::memory_order_acquire);
        return used >= Capacity ? 0 : Capacity - used;
    }

private:
    struct Cell {
        std::atomic<size_t> sequence;
        T value;
    };
    alignas(64) std::array<Cell, Capacity> cells_;
    alignas(64) std::atomic<size_t> enqueuePos_{0};
    alignas(64) std::atomic<size_t> dequeuePos_{0};
};

/** Performance event delivered to the audio thread. */
struct PerformanceEvent {
    enum class Type : uint8_t { NoteOn, NoteOff, Pedal, AllNotesOff, Morph, Expression, PitchBend };
    Type type = Type::NoteOn;
    uint8_t index = 0;   ///< MIDI note, or pedal id.
    float value = 0.0f;  ///< Velocity or pedal position.
    /**
     * Who plays it. 0, as everything live, goes through the keys: the splits, layers and
     * performers. A take's arranged tracks name a part instead (1 + `hk_part`), and their notes go
     * straight to that part, whatever its key range, so each track keeps its own sound.
     */
    uint8_t part = 0;
    /**
     * A keyboard of its own: 1 + `hk_part` when a MIDI channel was given to one part (a second
     * keyboard playing Lower, say). Its notes play that part across the whole keyboard and skip
     * the keys' splits; 0 for everything else.
     */
    uint8_t keyboard = 0;
};

}  // namespace hk

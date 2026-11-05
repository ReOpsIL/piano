/**
 * @file ObjectExchange.h
 * @brief Hands immutable objects from a worker thread to the audio thread and back.
 *
 * Protocol (one producer = worker, one consumer = audio thread):
 *  1. Worker builds an object and calls publish(). If a previously published
 *     object was never picked up, the worker deletes it itself (the audio
 *     thread can no longer obtain it once exchanged out).
 *  2. Audio thread calls acquire() at block start; on success it starts using
 *     the new object and hands the old one to retire().
 *  3. Worker periodically calls collectGarbage() to delete retired objects.
 * The audio thread therefore never allocates or frees.
 */
#pragma once

#include <atomic>
#include <memory>

#include "core/LockFreeQueue.h"

namespace hk {

template <typename T>
class ObjectExchange {
public:
    ObjectExchange() = default;
    ObjectExchange(const ObjectExchange&) = delete;
    ObjectExchange& operator=(const ObjectExchange&) = delete;

    ~ObjectExchange() {
        delete pending_.exchange(nullptr);
        collectGarbage();
    }

    /** Worker: offers a new object to the audio thread. */
    void publish(std::unique_ptr<T> object) {
        T* previous = pending_.exchange(object.release(), std::memory_order_acq_rel);
        delete previous;  // superseded before the audio thread saw it
    }

    /**
     * Audio thread: takes the pending object, if any. Returns null when there is
     * nothing new or when the retire queue has no room (the swap is then retried
     * next block, so the old object can always be retired without allocation).
     */
    T* acquire() noexcept {
        if (pending_.load(std::memory_order_relaxed) == nullptr) return nullptr;
        if (retired_.freeSpace() == 0) return nullptr;
        return pending_.exchange(nullptr, std::memory_order_acq_rel);
    }

    /** Audio thread: returns an object that is no longer referenced. */
    void retire(T* object) noexcept {
        if (object != nullptr) retired_.push(object);
    }

    /** Worker: deletes retired objects. */
    void collectGarbage() {
        T* object = nullptr;
        while (retired_.pop(object)) delete object;
    }

    bool hasPending() const noexcept { return pending_.load(std::memory_order_relaxed) != nullptr; }

private:
    std::atomic<T*> pending_{nullptr};
    MpmcQueue<T*, 16> retired_;
};

}  // namespace hk

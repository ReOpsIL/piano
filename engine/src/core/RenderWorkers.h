/**
 * @file RenderWorkers.h
 * @brief Real-time helper threads that render keyboard parts on other cores.
 *
 * Why this is not a thread pool. A pool wakes threads for each task and blocks while waiting, and
 * either can stall past an audio deadline. Here the helpers sleep between audio callbacks, and
 * during a callback they spin, so handing over a block costs a few atomics instead of a system
 * call. Rendering takes no lock. The one lock here guards the workgroup pointer, and is taken only
 * when the audio device changes.
 *
 * Why a late helper cannot cause a click by itself. Parts are claimed one at a time, and the audio
 * thread claims them too. If a helper wakes late or never, the audio thread just renders everything
 * it finds unclaimed, as it would with no helpers. Only a helper pre-empted in the middle of a part
 * makes the audio thread wait, and joining the device's workgroup is what keeps that rare: the
 * helpers then share the audio thread's deadline and its choice of cores.
 *
 * The order parts run in cannot change the sound. Each part renders into its own buffer, and the
 * Engine sums them afterwards in a fixed order, so the output is bit-identical to one thread.
 */
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

namespace hk {

class RenderWorkers {
public:
    static constexpr int32_t kMaxWorkers = 3;
    using Job = void (*)(void* context, int32_t index) noexcept;

    RenderWorkers();
    ~RenderWorkers();

    RenderWorkers(const RenderWorkers&) = delete;
    RenderWorkers& operator=(const RenderWorkers&) = delete;

    // ---- Control thread ------------------------------------------------------------------------
    /**
     * Starts `count` helpers (clamped to kMaxWorkers) for callbacks of `callbackSeconds`. Call
     * once, before audio runs. Each one calls `job`, so that must stay valid until destruction.
     */
    void start(int32_t count, double callbackSeconds, Job job, void* context);
    /**
     * Has the helpers join an os_workgroup_t (the audio device's, or null to leave). Retains it.
     * Call when the audio device changes, with audio stopped or running.
     */
    void setWorkgroup(void* workgroup) noexcept;
    int32_t count() const noexcept { return count_; }

    // ---- Audio thread --------------------------------------------------------------------------
    /** Wakes the helpers for one audio callback. */
    void beginCallback() noexcept;
    /** Sends them back to sleep. */
    void endCallback() noexcept;
    /** Runs `jobs` (at most 255) with job(context, 0..jobs-1) and returns when all have finished. */
    void run(int32_t jobs) noexcept;

private:
    void workerLoop(int32_t index) noexcept;
    bool claimAndRun(uint64_t ticket) noexcept;

    int32_t count_ = 0;
    Job job_ = nullptr;
    void* context_ = nullptr;
    double callbackSeconds_ = 0.005;
    std::array<std::thread, kMaxWorkers> threads_{};
    std::array<uint32_t, kMaxWorkers> semaphores_{};  ///< mach semaphores.

    // Generation, job count and next job in one word: a helper that read a stale block cannot
    // claim from the new one, because its compare-and-swap fails.
    alignas(64) std::atomic<uint64_t> ticket_{0};
    alignas(64) std::atomic<int32_t> finished_{0};
    alignas(64) std::atomic<bool> active_{false};
    std::atomic<bool> stopping_{false};
    std::mutex workgroupMutex_;  ///< Held to swap workgroup_, and to read and retain it as one step.
    void* workgroup_ = nullptr;
    std::atomic<uint32_t> workgroupGeneration_{0};
    uint64_t generation_ = 0;  ///< Audio thread only.
};

}  // namespace hk

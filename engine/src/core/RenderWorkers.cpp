/**
 * @file RenderWorkers.cpp
 * @brief Helper threads: scheduling, workgroup membership and the claim protocol.
 */
#include "core/RenderWorkers.h"

#include <algorithm>
#include <cstdlib>

#include "dsp/Denormals.h"

#if defined(__APPLE__)
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/semaphore.h>
#include <mach/task.h>
#include <mach/thread_policy.h>
#include <os/object.h>
#include <os/workgroup.h>
#include <pthread.h>
#endif

namespace hk {
namespace {

constexpr uint64_t kJobBits = 8;  ///< Each of the next-job and job-count fields in a ticket.
constexpr uint64_t kJobMask = (1u << kJobBits) - 1;

constexpr uint64_t makeTicket(uint64_t generation, uint64_t jobs, uint64_t next) noexcept {
    return (generation << (2 * kJobBits)) | (jobs << kJobBits) | next;
}

/** Tells the core this thread is spinning, which saves power and helps the sibling threads. */
inline void relax() noexcept {
#if defined(__aarch64__)
    __asm__ __volatile__("yield");
#elif defined(__x86_64__)
    __builtin_ia32_pause();
#endif
}

#if defined(__APPLE__)
/** Makes the calling thread real-time, like the audio thread it helps. */
void becomeRealTime(double callbackSeconds) noexcept {
    mach_timebase_info_data_t timebase{};
    mach_timebase_info(&timebase);
    const double ticksPerSecond = 1e9 * static_cast<double>(timebase.denom) / static_cast<double>(timebase.numer);
    thread_time_constraint_policy_data_t policy{};
    policy.period = static_cast<uint32_t>(callbackSeconds * ticksPerSecond);
    policy.computation = static_cast<uint32_t>(0.5 * callbackSeconds * ticksPerSecond);
    policy.constraint = policy.period;
    policy.preemptible = 1;
    thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                      reinterpret_cast<thread_policy_t>(&policy), THREAD_TIME_CONSTRAINT_POLICY_COUNT);
}
#endif

}  // namespace

RenderWorkers::RenderWorkers() = default;

RenderWorkers::~RenderWorkers() {
    if (count_ == 0) return;
    stopping_.store(true, std::memory_order_release);
#if defined(__APPLE__)
    for (int32_t i = 0; i < count_; ++i) semaphore_signal(semaphores_[static_cast<size_t>(i)]);
#endif
    for (int32_t i = 0; i < count_; ++i) threads_[static_cast<size_t>(i)].join();
#if defined(__APPLE__)
    for (int32_t i = 0; i < count_; ++i) semaphore_destroy(mach_task_self(), semaphores_[static_cast<size_t>(i)]);
    if (workgroup_ != nullptr) os_release(workgroup_);
    workgroup_ = nullptr;
#endif
}

void RenderWorkers::start(int32_t count, double callbackSeconds, Job job, void* context) {
#if defined(__APPLE__)
    if (count_ != 0) return;
    job_ = job;
    context_ = context;
    callbackSeconds_ = callbackSeconds;
    const int32_t wanted = std::clamp(count, 0, kMaxWorkers);
    for (int32_t i = 0; i < wanted; ++i) {
        semaphore_t semaphore = 0;
        if (semaphore_create(mach_task_self(), &semaphore, SYNC_POLICY_FIFO, 0) != KERN_SUCCESS) break;
        semaphores_[static_cast<size_t>(i)] = semaphore;
        count_ = i + 1;
    }
    for (int32_t i = 0; i < count_; ++i) {
        threads_[static_cast<size_t>(i)] = std::thread([this, i] { workerLoop(i); });
    }
#else
    (void)count, (void)callbackSeconds, (void)job, (void)context;
#endif
}

void RenderWorkers::setWorkgroup(void* workgroup) noexcept {
#if defined(__APPLE__)
    if (workgroup != nullptr) os_retain(workgroup);
    {
        // Under the lock, so a helper cannot read the old group, have it released here, and then
        // retain an object that may already be gone.
        const std::lock_guard<std::mutex> lock(workgroupMutex_);
        void* previous = workgroup_;
        workgroup_ = workgroup;
        if (previous != nullptr) os_release(previous);
    }
    workgroupGeneration_.fetch_add(1, std::memory_order_acq_rel);
    // Wake the helpers so they change groups now, and not during the next audio callback.
    for (int32_t i = 0; i < count_; ++i) semaphore_signal(semaphores_[static_cast<size_t>(i)]);
#else
    (void)workgroup;
#endif
}

void RenderWorkers::workerLoop(int32_t index) noexcept {
#if defined(__APPLE__)
    ScopedFlushDenormals flushDenormals;  // the audio thread's setting does not reach this thread
    becomeRealTime(callbackSeconds_);
    os_workgroup_t joined = nullptr;
    os_workgroup_join_token_s token{};
    uint32_t seenGroup = 0;

    while (true) {
        semaphore_wait(semaphores_[static_cast<size_t>(index)]);
        if (stopping_.load(std::memory_order_acquire)) break;

        const uint32_t group = workgroupGeneration_.load(std::memory_order_acquire);
        if (group != seenGroup) {
            seenGroup = group;
            if (joined != nullptr) {
                os_workgroup_leave(joined, &token);
                os_release(joined);
                joined = nullptr;
            }
            // Retained here, so the group outlives setWorkgroup() replacing it. Read and retained
            // under the lock: between the two, setWorkgroup() could otherwise release it.
            os_workgroup_t candidate = nullptr;
            {
                const std::lock_guard<std::mutex> lock(workgroupMutex_);
                candidate = static_cast<os_workgroup_t>(workgroup_);
                if (candidate != nullptr) os_retain(candidate);
            }
            if (candidate != nullptr) {
                if (os_workgroup_join(candidate, &token) == 0) {
                    joined = candidate;
                } else {
                    os_release(candidate);
                }
            }
        }

        while (active_.load(std::memory_order_acquire)) {
            const uint64_t ticket = ticket_.load(std::memory_order_acquire);
            if (!claimAndRun(ticket)) relax();
        }
    }
    if (joined != nullptr) {
        os_workgroup_leave(joined, &token);
        os_release(joined);
    }
#else
    (void)index;
#endif
}

bool RenderWorkers::claimAndRun(uint64_t ticket) noexcept {
    const uint64_t next = ticket & kJobMask;
    const uint64_t jobs = (ticket >> kJobBits) & kJobMask;
    if (next >= jobs) return false;
    if (!ticket_.compare_exchange_weak(ticket, ticket + 1, std::memory_order_acq_rel, std::memory_order_relaxed)) {
        return false;
    }
    job_(context_, static_cast<int32_t>(next));
    finished_.fetch_add(1, std::memory_order_acq_rel);
    return true;
}

void RenderWorkers::beginCallback() noexcept {
#if defined(__APPLE__)
    active_.store(true, std::memory_order_release);
    for (int32_t i = 0; i < count_; ++i) semaphore_signal(semaphores_[static_cast<size_t>(i)]);
#endif
}

void RenderWorkers::endCallback() noexcept { active_.store(false, std::memory_order_release); }

void RenderWorkers::run(int32_t jobs) noexcept {
    finished_.store(0, std::memory_order_relaxed);
    ++generation_;
    ticket_.store(makeTicket(generation_, static_cast<uint64_t>(jobs), 0), std::memory_order_release);

    // The audio thread does its share and then anything nobody has started.
    while (true) {
        const uint64_t ticket = ticket_.load(std::memory_order_acquire);
        if ((ticket & kJobMask) >= static_cast<uint64_t>(jobs)) break;
        claimAndRun(ticket);
    }
    while (finished_.load(std::memory_order_acquire) < jobs) relax();
}

}  // namespace hk

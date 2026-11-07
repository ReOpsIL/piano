/**
 * @file main.cpp
 * @brief hk_bench: measures real-time performance of the engine.
 *
 * Scenario: sustain pedal down, a dense passage of chords across the whole keyboard (so up to 88
 * keys ring plus full sympathetic resonance), rendered in 256-frame callbacks. Reports the average
 * load, the worst single callback against its deadline, and how many missed it.
 *
 * Usage: hk_bench [sampleRate] [sympathetic|-] [layered] [threads=N] [frames=N] [realtime] [stress]
 *  - layered:  the heaviest patch the engine supports: all four parts across the whole keyboard,
 *              two of them full acoustic pianos, the others a unison pad and dense particles, over
 *              rain.
 *  - threads=N: N helper threads render parts, as in the app.
 *  - frames=N: callback size. Default 256.
 *  - realtime: a true audio thread. Runs at real time-constraint priority in an audio workgroup,
 *              paced to the real period, so the numbers mean what they mean in the app. Without it
 *              the benchmark runs flat out at normal priority, which other work can pre-empt: a
 *              high worst callback then says more about the machine than the engine.
 *  - stress:   the worst playing we can think of: ten-note chords, pedal changes and patch changes
 *              while everything rings.
 *
 * Exit code 1 if a realtime run misses a deadline.
 */
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#if defined(__APPLE__)
#include <AudioToolbox/AudioWorkInterval.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <mach/mach.h>
#include <os/workgroup.h>
#include <pthread.h>
#endif

#include "core/Engine.h"
#include "core/Parameters.h"
#include "core/Presets.h"
#include "hk_engine.h"

namespace {

#if defined(__APPLE__)
/** A true audio thread: time-constraint priority inside its own audio workgroup. */
class RealTimeThread {
public:
    explicit RealTimeThread(double periodSeconds) {
        mach_timebase_info_data_t timebase{};
        mach_timebase_info(&timebase);
        ticksPerSecond_ = 1e9 * static_cast<double>(timebase.denom) / static_cast<double>(timebase.numer);
        period_ = static_cast<uint64_t>(periodSeconds * ticksPerSecond_);

        thread_time_constraint_policy_data_t policy{};
        policy.period = static_cast<uint32_t>(period_);
        policy.computation = static_cast<uint32_t>(period_ / 2);
        policy.constraint = static_cast<uint32_t>(period_);
        policy.preemptible = 1;
        thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                          reinterpret_cast<thread_policy_t>(&policy), THREAD_TIME_CONSTRAINT_POLICY_COUNT);

        group_ = AudioWorkIntervalCreate("hk_bench", OS_CLOCK_MACH_ABSOLUTE_TIME, nullptr);
        if (group_ != nullptr) (void)os_workgroup_join(group_, &token_);
        next_ = mach_absolute_time() + period_;
    }
    ~RealTimeThread() {
        if (group_ != nullptr) os_workgroup_leave(group_, &token_);
    }
    os_workgroup_t group() const noexcept { return group_; }

    /** Waits for the next period and opens its work interval. */
    void beginCycle() noexcept {
        mach_wait_until(next_);
        const uint64_t now = mach_absolute_time();
        if (group_ != nullptr) (void)os_workgroup_interval_start(group_, now, now + period_, nullptr);
        next_ += period_;
    }
    void endCycle() noexcept {
        if (group_ != nullptr) (void)os_workgroup_interval_finish(group_, nullptr);
    }

private:
    double ticksPerSecond_ = 0.0;
    uint64_t period_ = 0, next_ = 0;
    os_workgroup_interval_t group_ = nullptr;
    os_workgroup_join_token_s token_{};
};
#endif

/** Asks for the performance cores when not running as a true audio thread. */
void preferPerformanceCores() {
#if defined(__APPLE__)
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);
#endif
}

/** Index of a factory preset, or -1. */
int presetIndex(const char* name) {
    const auto presets = hk::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        if (std::string(presets[i].name) == name) return static_cast<int>(i);
    }
    return -1;
}

/** Enables `part` with `preset` over the whole keyboard. */
void addFullRangePart(hk::Engine& engine, int32_t part, const char* preset) {
    engine.applyPartPreset(part, presetIndex(preset));
    hk::PartSettings s = engine.partSettings(part);
    s.enabled = true;
    s.keyLow = HK_FIRST_KEY;
    s.keyHigh = HK_LAST_KEY;
    s.receivePedals = true;
    s.lowNotePriority = false;
    engine.setPart(part, s);
}

}  // namespace

int main(int argc, char** argv) {
    const double fs = argc > 1 ? std::atof(argv[1]) : 48000.0;
    int32_t callback = 256;
    bool layered = false, realtime = false, stress = false, band = false;
    int32_t threads = 0;
    for (int i = 3; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "layered") layered = true;
        if (arg == "band") band = true;
        if (arg == "realtime") realtime = true;
        if (arg == "stress") stress = true;
        if (arg.rfind("threads=", 0) == 0) threads = std::atoi(arg.c_str() + 8);
        if (arg.rfind("frames=", 0) == 0) callback = std::atoi(arg.c_str() + 7);
    }
    const double seconds = 12.0;

    hk::Engine engine(fs, callback);
    if (argc > 2 && std::strcmp(argv[2], "-") != 0) {
        engine.params().set(hk::ParamId::Sympathetic, static_cast<float>(std::atof(argv[2])));
    }
    if (layered) {
        addFullRangePart(engine, HK_PART_COUPLED, "Concert Grand");
        addFullRangePart(engine, HK_PART_LOWER, "Warm Pad");
        addFullRangePart(engine, HK_PART_PEDAL, "Shimmer Haze");
        engine.params().set(hk::ParamId::AmbienceScene, 1.0f);
    }
    if (band) {
        // A busy style that uses both of the band's parts, on top of whatever else is playing.
        engine.setBandChart("Dm7 G7 | Cmaj7 A7 | Dm7 G7 | Em7 A7", 0);
        hk::BandSettings settings;
        settings.busy = 1.0f;
        engine.setBandSettings(settings, 200.0f);
        engine.playBand();
    }
    engine.setPedal(hk::Pedal::Sustain, 1.0f);
    std::vector<float> l(static_cast<size_t>(callback)), r(static_cast<size_t>(callback));

    if (threads > 0) engine.startRenderWorkers(threads, callback / fs);

    // Stress: patches change underneath the playing, from a normal thread, as the UI does.
    std::atomic<bool> finished{false};
    std::thread patchChanges;
    if (stress) {
        patchChanges = std::thread([&] {
            const char* const patches[] = {"Warm Pad", "Stadium Brass", "Silk Strings", "Poly Keys"};
            int i = 0;
            while (!finished.load()) {
                std::this_thread::sleep_for(std::chrono::milliseconds(1500));
                engine.applyPartPreset(HK_PART_LOWER, presetIndex(patches[i++ % 4]));
            }
        });
    }

#if defined(__APPLE__)
    std::unique_ptr<RealTimeThread> audioThread;
    if (realtime) {
        audioThread = std::make_unique<RealTimeThread>(callback / fs);
        engine.setRenderWorkgroup(audioThread->group());
        std::this_thread::sleep_for(std::chrono::milliseconds(20));  // the helpers join as they wake
    }
#endif
    if (!realtime) preferPerformanceCores();

    const auto frames = static_cast<int64_t>(seconds * fs);
    const int64_t chordEvery = std::max<int64_t>(1, 1280 / callback);  // about 27 ms x 2 at 256 frames
    double total = 0.0, worst = 0.0;
    int64_t worstIndex = 0;
    std::vector<double> times;
    times.reserve(static_cast<size_t>(frames / callback) + 1);
    int note = 21;
    int maxVoices = 0;
    bool pedalDown = true;
    for (int64_t pos = 0, cb = 0; pos < frames; pos += callback, ++cb) {
#if defined(__APPLE__)
        if (audioThread) audioThread->beginCycle();
#endif
        const bool events = cb % (2 * chordEvery) == 0;
        // Every ~50 ms strike a chord, walking up and down the keyboard.
        if (events) {
            const int size = stress && (cb / (2 * chordEvery)) % 8 == 0 ? 10 : 4;
            for (int i = 0; i < size; ++i) {
                engine.noteOn(21 + (note + i * 7) % 88, 0.5f + 0.4f * static_cast<float>((cb / 10) % 3) / 2.0f);
            }
            note = (note + 5) % 88;
        }
        if (stress && cb % 300 == 150) {
            pedalDown = !pedalDown;
            engine.setPedal(hk::Pedal::Sustain, pedalDown ? 1.0f : 0.0f);
        }
        const auto t0 = std::chrono::steady_clock::now();
        engine.render(l.data(), r.data(), callback);
        const std::chrono::duration<double> dt = std::chrono::steady_clock::now() - t0;
#if defined(__APPLE__)
        if (audioThread) audioThread->endCycle();
#endif
        total += dt.count();
        if (dt.count() > worst) {
            worst = dt.count();
            worstIndex = cb;
        }
        times.push_back(dt.count());
        maxVoices = std::max(maxVoices, engine.status().activeVoices);
    }
    finished.store(true);
    if (patchChanges.joinable()) patchChanges.join();

    const double deadline = callback / fs;
    const uint32_t missed = engine.status().missedDeadlines;
    std::printf("fs %.0f Hz, %d-frame callbacks, %.0f s rendered%s%s%s, %d render thread(s)\n", fs, callback, seconds,
                layered ? ", all four parts" : "", realtime ? ", real-time thread" : "", stress ? ", stress" : "", 1 + threads);
    std::printf("average load: %.1f %% of one core\n", 100.0 * total / seconds);
    std::printf("worst callback: %.2f ms (%.1f %% of %.2f ms deadline)\n", worst * 1e3, 100.0 * worst / deadline,
                deadline * 1e3);
    std::printf("worst callback index: %lld\n", static_cast<long long>(worstIndex));
    std::sort(times.begin(), times.end());
    std::printf("p50 %.3f ms, p99 %.3f ms, p99.9 %.3f ms\n", times[times.size() / 2] * 1e3,
                times[times.size() * 99 / 100] * 1e3, times[times.size() * 999 / 1000] * 1e3);
    std::printf("max simultaneous voices: %d\n", maxVoices);
    std::printf("missed deadlines: %u\n", missed);
    return realtime && missed > 0 ? 1 : 0;
}

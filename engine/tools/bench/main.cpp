/**
 * @file main.cpp
 * @brief hk_bench — measures real-time performance of the engine.
 *
 * Scenario: sustain pedal down, a dense passage of chords across the whole
 * keyboard (so up to 88 keys ring plus full sympathetic resonance), rendered
 * in 256-frame callbacks. Reports the average real-time load and the worst
 * single callback relative to its deadline.
 *
 * Usage: hk_bench [sampleRate] [sympathetic|-] [layered]
 * "layered" plays the heaviest patch the engine supports: all four parts across the whole
 * keyboard, two of them full acoustic pianos, the others a unison pad and dense particles, over
 * rain.
 */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <pthread.h>
#endif

#include "core/Engine.h"
#include "core/Parameters.h"
#include "core/Presets.h"
#include "hk_engine.h"

namespace {

/**
 * Asks for the performance cores. This cannot make the benchmark a true audio thread: a real one
 * sits in the audio device's workgroup, and without that a time-constraint thread lands on the
 * efficiency cores and renders about three times slower. So other work on the machine can still
 * pre-empt it. A high worst callback with a normal p99.9, on a callback with no events, is the
 * machine rather than the engine. Compare budgets on an idle machine.
 */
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
    const int32_t callback = 256;
    const double seconds = 12.0;

    hk::Engine engine(fs, callback);
    if (argc > 2 && std::strcmp(argv[2], "-") != 0) {
        engine.params().set(hk::ParamId::Sympathetic, static_cast<float>(std::atof(argv[2])));
    }
    const bool layered = argc > 3 && std::strcmp(argv[3], "layered") == 0;
    if (layered) {
        addFullRangePart(engine, HK_PART_COUPLED, "Concert Grand");
        addFullRangePart(engine, HK_PART_LOWER, "Warm Pad");
        addFullRangePart(engine, HK_PART_PEDAL, "Shimmer Haze");
        engine.params().set(hk::ParamId::AmbienceScene, 1.0f);
    }
    engine.setPedal(hk::Pedal::Sustain, 1.0f);
    std::vector<float> l(callback), r(callback);

    preferPerformanceCores();
    const auto frames = static_cast<int64_t>(seconds * fs);
    double total = 0.0, worst = 0.0;
    int64_t worstIndex = 0;
    std::vector<double> times;
    int note = 21;
    int maxVoices = 0;
    for (int64_t pos = 0, cb = 0; pos < frames; pos += callback, ++cb) {
        // Every ~50 ms strike a 4-note chord, walking up and down the keyboard.
        if (cb % 10 == 0) {
            for (int i = 0; i < 4; ++i) {
                engine.noteOn(21 + (note + i * 7) % 88, 0.5f + 0.4f * static_cast<float>((cb / 10) % 3) / 2.0f);
            }
            note = (note + 5) % 88;
        }
        const auto t0 = std::chrono::steady_clock::now();
        engine.render(l.data(), r.data(), callback);
        const std::chrono::duration<double> dt = std::chrono::steady_clock::now() - t0;
        total += dt.count();
        if (dt.count() > worst) {
            worst = dt.count();
            worstIndex = cb;
        }
        times.push_back(dt.count());
        maxVoices = std::max(maxVoices, engine.status().activeVoices);
    }
    const double deadline = callback / fs;
    std::printf("fs %.0f Hz, %d-frame callbacks, %.0f s rendered%s\n", fs, callback, seconds,
                layered ? ", all four parts" : "");
    std::printf("average load: %.1f %% of one core\n", 100.0 * total / seconds);
    std::printf("worst callback: %.2f ms (%.1f %% of %.2f ms deadline)\n", worst * 1e3, 100.0 * worst / deadline,
                deadline * 1e3);
    std::printf("worst callback index: %lld (%s)\n", static_cast<long long>(worstIndex),
                worstIndex % 10 == 0 ? "with note-ons" : "no events");
    std::sort(times.begin(), times.end());
    std::printf("p50 %.3f ms, p99 %.3f ms, p99.9 %.3f ms\n", times[times.size() / 2] * 1e3,
                times[times.size() * 99 / 100] * 1e3, times[times.size() * 999 / 1000] * 1e3);
    std::printf("max simultaneous voices: %d\n", maxVoices);
    return 0;
}

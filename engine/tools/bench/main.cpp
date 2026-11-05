/**
 * @file main.cpp
 * @brief hk_bench — measures real-time performance of the engine.
 *
 * Scenario: sustain pedal down, a dense passage of chords across the whole
 * keyboard (so up to 88 keys ring plus full sympathetic resonance), rendered
 * in 256-frame callbacks. Reports the average real-time load and the worst
 * single callback relative to its deadline.
 */
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "core/Engine.h"
#include "core/Parameters.h"

int main(int argc, char** argv) {
    const double fs = argc > 1 ? std::atof(argv[1]) : 48000.0;
    const int32_t callback = 256;
    const double seconds = 12.0;

    hk::Engine engine(fs, callback);
    if (argc > 2) engine.params().set(hk::ParamId::Sympathetic, static_cast<float>(std::atof(argv[2])));
    engine.setPedal(hk::Pedal::Sustain, 1.0f);
    std::vector<float> l(callback), r(callback);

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
    std::printf("fs %.0f Hz, %d-frame callbacks, %.0f s rendered\n", fs, callback, seconds);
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

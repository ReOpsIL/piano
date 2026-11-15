/**
 * @file main.cpp
 * @brief hk_param_audit: proves that every control reaches the engine and changes the sound.
 *
 * For each parameter, on each instrument it claims to apply to, this tool:
 *  1. Checks the UI can show it: its group must apply to that instrument too, or the app's
 *     filtering would hide the control.
 *  2. Sets its lowest, middle and highest values (every option, for a choice) and reads each back.
 *  3. Renders a short musical phrase at each value and compares it with the phrase at the
 *     parameter's starting value.
 *
 * Rendering is deterministic, so a control that reaches nothing gives an exact null, not merely a
 * small difference. Controls that only matter in some state (a rate with its effect off) get that
 * state from `prerequisites`.
 *
 * FAIL means a control does nothing audible at any value, or does not hold the value it was given,
 * or cannot be shown. WARN means it works, but some of its range does nothing.
 *
 * Usage: hk_param_audit [--part coupled] [--filter text] [--report FILE]
 * With --part, controls are set on that part with Main turned down, which also proves that each
 * part reads its own parameters. Exit code 1 if anything fails.
 */
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "core/Engine.h"
#include "core/Parameters.h"
#include "core/Presets.h"
#include "hk_engine.h"
#include "Sweep.h"

namespace {

using hk::ParamId;
using namespace hk::audit;

constexpr double kAudibleDb = -50.0;  ///< Difference energy relative to the signal.

double differenceDb(const Audio& a, const Audio& b) {
    double signal = 0.0, difference = 0.0;
    const size_t n = std::min(a.samples.size(), b.samples.size());
    for (size_t i = 0; i < n; ++i) {
        signal += static_cast<double>(a.samples[i]) * a.samples[i];
        const double d = static_cast<double>(a.samples[i]) - b.samples[i];
        difference += d * d;
    }
    return 10.0 * std::log10((difference + 1e-30) / (signal + 1e-30));
}

/** One value to try. */
struct Probe {
    float value;
    std::string label;
};

std::vector<Probe> probesFor(const hk::ParamSpec& spec, float current) {
    std::vector<Probe> probes;
    const auto add = [&](float value, std::string label) {
        if (std::abs(value - current) > 1e-6f * std::max(1.0f, std::abs(current))) {
            probes.push_back({value, std::move(label)});
        }
    };
    if (spec.flags & (HK_PARAM_FLAG_CHOICE | HK_PARAM_FLAG_TOGGLE)) {
        for (float v = spec.minValue; v <= spec.maxValue + 0.5f; v += 1.0f) add(v, "option " + std::to_string(static_cast<int>(v)));
        return probes;
    }
    add(spec.minValue, "min");
    if (spec.flags & HK_PARAM_FLAG_LOG) {
        add(std::sqrt(spec.minValue * spec.maxValue), "mid");
    } else if (spec.flags & HK_PARAM_FLAG_INTEGER) {
        add(std::round(0.5f * (spec.minValue + spec.maxValue)), "mid");
    } else {
        add(0.5f * (spec.minValue + spec.maxValue), "mid");
    }
    add(spec.maxValue, "max");
    return probes;
}

struct Job {
    int32_t index;
    const InstrumentContext* instrument;
};

struct Result {
    std::string id, group, instrument, status, detail;
};

Result audit(const Job& job, int32_t part) {
    const hk::ParamSpec& spec = hk::paramTable()[static_cast<size_t>(job.index)];
    const auto id = static_cast<ParamId>(job.index);
    Result result{spec.id, spec.group, job.instrument->name, "ok", ""};

    // Would the app show this control for this instrument?
    bool shown = false;
    for (const hk::GroupSpec& group : hk::groupTable()) {
        if (std::strcmp(group.name, spec.group) == 0) shown = (group.instruments & job.instrument->mask) != 0;
    }
    if (!shown) {
        result.status = "FAIL";
        result.detail = "its group is hidden for this instrument";
        return result;
    }

    const Overrides overrides = prerequisites(id, job.instrument->mask);
    Audio base;
    float current = 0.0f;
    render(*job.instrument, part, overrides, id, nullptr, base, &current);

    std::vector<std::string> silent;
    std::string readings;
    int audible = 0, tried = 0;
    for (const Probe& probe : probesFor(spec, current)) {
        Audio changed;
        float value = probe.value, heard = 0.0f;
        render(*job.instrument, part, overrides, id, &value, changed, &heard);
        if (std::abs(heard - probe.value) > 1e-3f * std::max(1.0f, std::abs(probe.value))) {
            result.status = "FAIL";
            result.detail += "set " + std::to_string(probe.value) + ", read " + std::to_string(heard) + "; ";
        }
        const double db = differenceDb(base, changed);
        char text[64];
        std::snprintf(text, sizeof text, "%s %.0f dB  ", probe.label.c_str(), db);
        readings += text;
        ++tried;
        if (db > kAudibleDb) {
            ++audible;
        } else {
            silent.push_back(probe.label);
        }
    }
    if (tried == 0) {
        result.status = "FAIL";
        result.detail = "no value to try";
    } else if (audible == 0) {
        result.status = "FAIL";
        result.detail += "no audible change: " + readings;
    } else if (!silent.empty() && result.status == "ok") {
        result.status = "WARN";
        result.detail = "part of its range does nothing: " + readings;
    } else if (result.status == "ok") {
        result.detail = readings;
    }
    return result;
}

}  // namespace

int main(int argc, char** argv) {
    int32_t part = HK_PART_MAIN;
    std::string filter, reportPath;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--part" && i + 1 < argc) {
            const std::string name = argv[++i];
            part = name == "lower" ? HK_PART_LOWER : name == "coupled" ? HK_PART_COUPLED : name == "pedal" ? HK_PART_PEDAL : HK_PART_MAIN;
        } else if (a == "--filter" && i + 1 < argc) {
            filter = argv[++i];
        } else if (a == "--report" && i + 1 < argc) {
            reportPath = argv[++i];
        }
    }

    std::vector<Job> jobs;
    for (int32_t i = 0; i < hk::kParamCount; ++i) {
        const hk::ParamSpec& spec = hk::paramTable()[static_cast<size_t>(i)];
        if (spec.flags & HK_PARAM_FLAG_HIDDEN) continue;
        if (!filter.empty() && std::string(spec.id).find(filter) == std::string::npos) continue;
        if (part != HK_PART_MAIN && isShared(spec)) continue;  // these belong to Main
        // These act on what another part plays, which this sweep does not set up. hk_tests covers them.
        const auto id = static_cast<ParamId>(i);
        if (id == ParamId::ParticleFreeze || id == ParamId::ParticleRegion) continue;
        if (id == ParamId::BendRange) continue;  // only heard with the wheel moved
        for (const InstrumentContext& instrument : kInstruments) {
            if (spec.instruments & instrument.mask) {
                // A patch-wide control does not depend on the instrument: one is enough.
                jobs.push_back({i, &instrument});
                if (isShared(spec) && spec.instruments == hk::kMaskAll) break;
            }
        }
    }

    std::vector<Result> results(jobs.size());
    std::atomic<size_t> next{0}, done{0};
    std::mutex printMutex;
    const unsigned workers = std::max(2u, std::thread::hardware_concurrency() - 1);
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < workers; ++t) {
        threads.emplace_back([&] {
            for (size_t i = next++; i < jobs.size(); i = next++) {
                results[i] = audit(jobs[i], part);
                const size_t finished = ++done;
                if (finished % 25 == 0) {
                    const std::lock_guard<std::mutex> lock(printMutex);
                    std::fprintf(stderr, "  %zu of %zu\n", finished, jobs.size());
                }
            }
        });
    }
    for (std::thread& thread : threads) thread.join();

    int failed = 0, warned = 0, passed = 0;
    for (const Result& r : results) {
        if (r.status == "FAIL") ++failed;
        else if (r.status == "WARN") ++warned;
        else ++passed;
    }
    std::vector<const Result*> sorted;
    for (const Result& r : results) sorted.push_back(&r);
    std::stable_sort(sorted.begin(), sorted.end(), [](const Result* a, const Result* b) {
        return (a->status == "FAIL") > (b->status == "FAIL");
    });
    for (const Result* r : sorted) {
        if (r->status != "ok") {
            std::printf("%-5s %-22s %-10s %s\n", r->status.c_str(), r->id.c_str(), r->instrument.c_str(), r->detail.c_str());
        }
    }
    std::printf("\n%zu checks: %d pass, %d warn, %d fail\n", results.size(), passed, warned, failed);

    if (!reportPath.empty()) {
        if (FILE* file = std::fopen(reportPath.c_str(), "w")) {
            std::fprintf(file, "status,parameter,group,instrument,detail\n");
            for (const Result& r : results) {
                std::fprintf(file, "%s,%s,%s,%s,\"%s\"\n", r.status.c_str(), r.id.c_str(), r.group.c_str(),
                             r.instrument.c_str(), r.detail.c_str());
            }
            std::fclose(file);
        }
    }
    return failed > 0 ? 1 : 0;
}

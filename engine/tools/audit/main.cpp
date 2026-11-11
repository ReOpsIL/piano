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

namespace {

using hk::ParamId;

constexpr double kFs = 48000.0;
constexpr double kAudibleDb = -50.0;  ///< Difference energy relative to the signal.
constexpr double kPhraseSeconds = 3.0;

using Overrides = std::vector<std::pair<ParamId, float>>;

/** The sound each instrument is judged on. */
struct InstrumentContext {
    uint32_t mask;
    const char* name;
    const char* preset;
};
constexpr std::array<InstrumentContext, 8> kInstruments = {{
    {hk::kMaskAcoustic, "acoustic", "Concert Grand"},
    {hk::kMaskElectric, "electric", "Tine Stage"},
    {hk::kMaskOrgan, "organ", "Gospel"},
    {hk::kMaskSynth, "synth", "Unison Lead"},
    {hk::kMaskParticles, "particles", "Frozen Bells"},
    {hk::kMaskModal, "modal", "Vibraphone"},
    {hk::kMaskGuitar, "guitar", "Spanish Cedar"},
    {hk::kMaskDrums, "drums", "Studio Kit"},
}};

/** State a control needs before it can do anything. */
Overrides prerequisites(ParamId id, uint32_t instrument) {
    using P = ParamId;
    switch (id) {
        case P::TemperamentKey: return {{P::Temperament, 2.0f}};
        case P::GuitarDrive: return {{P::GuitarType, 7.0f}};
        case P::MechanicalNoise: return {{P::PedalNoise, 1.0f}};
        case P::HammerKnock: return {{P::HammerNoise, 1.0f}};
        case P::FxPhaserRate: return {{P::FxPhaser, 0.8f}};
        case P::FxChorusRate: return {{P::FxChorus, 0.8f}};
        case P::FxDelayTime:
        case P::FxDelayFeedback: return {{P::FxDelay, 0.8f}};
        case P::PercHarmonic:
        case P::PercDecay:
        case P::PercVolume: return {{P::PercOn, 1.0f}};
        case P::EpTremoloRate:
        case P::EpTremoloStereo: return {{P::EpTremoloDepth, 0.8f}};
        case P::RotarySpeed:
        case P::RotaryBalance:
        case P::RotaryMicDistance:
            if (instrument == hk::kMaskElectric) return {{P::FxRotary, 1.0f}};
            return {{P::RotaryMix, 1.0f}};
        case P::RotaryMix:
            if (instrument == hk::kMaskElectric) return {{P::FxRotary, 1.0f}};
            return {};
        case P::Tempo:
        case P::ArpMode:
        case P::ArpRate:
        case P::ArpOctaves:
        case P::ArpGate:
        case P::ArpHold: return {{P::ArpOn, 1.0f}};
        case P::FxDelaySync: return {{P::FxDelay, 0.8f}};
        case P::ModalTremoloRate: return {{P::ModalTremolo, 0.8f}};
        case P::SynthLfoSync: return {{P::SynthVibrato, 0.6f}};
        case P::SynthSpread: return {{P::SynthUnison, 3.0f}};
        case P::SynthPulseWidth: return {{P::SynthWave1, 1.0f}};
        case P::SynthLfoPulse: return {{P::SynthWave1, 1.0f}, {P::SynthLfoRate, 3.0f}};
        case P::SynthSync: return {{P::SynthOsc2Semitones, -7.0f}};
        case P::SynthPolyEnv: return {{P::SynthFilterEnv, 0.7f}, {P::SynthCutoff, 300.0f}};
        case P::SynthPolyDest: return {{P::SynthPolyOsc, 0.3f}};
        case P::SynthLfoShape:
        case P::SynthLfoDelay: return {{P::SynthVibrato, 0.6f}, {P::SynthLfoRate, 3.0f}};
        case P::SynthFilterAttack:
        case P::SynthFilterDecay:
        case P::SynthFilterSustain:
        case P::SynthFilterRelease: return {{P::SynthFilterEnv, 0.7f}, {P::SynthCutoff, 300.0f}};
        case P::AmbienceBlend: return {{P::AmbienceScene, 1.0f}, {P::AmbienceScene2, 2.0f}};
        case P::AmbienceLevel:
        case P::AmbienceTone:
        case P::AmbienceMotion:
        case P::AmbienceDistance:
        case P::AmbienceWidth:
        case P::AmbienceDuck:
        case P::AmbienceEvolve:
        case P::AmbienceDetail:
        case P::AmbienceDrift:
        case P::AmbienceSwell:
        case P::AmbienceFollow: return {{P::AmbienceScene, 1.0f}};
        case P::AmbienceLowCut: return {{P::AmbienceScene, 4.0f}};
        case P::AmbienceKey: return {{P::AmbienceScene, 22.0f}, {P::AmbienceMotion, 1.0f}};
        case P::AmbienceSwellTime: return {{P::AmbienceScene, 1.0f}, {P::AmbienceSwell, 0.8f}};
        case P::AmbienceScene2: return {{P::AmbienceScene, 1.0f}};
        default: return {};
    }
}

/** Part of the patch rather than of a part, so these stay on Main. */
bool isShared(const hk::ParamSpec& spec) {
    const std::string group = spec.group;
    const bool sharedGroup = group == "Room" || group == "Output" || group == "Ambience" || group == "Surroundings" || group == "Tempo";
    return sharedGroup && std::strcmp(spec.id, "instrument") != 0;
}

struct Audio {
    std::vector<float> samples;
};

/** Plays the phrase: a chord, a release, the pedal, staccato notes and a fast run. */
void playPhrase(hk::Engine& engine, Audio& out) {
    struct Event { double t; int type; int note; float value; };  // 0 on, 1 off, 2 pedal
    std::vector<Event> events = {
        {0.0, 0, 48, 0.7f}, {0.0, 0, 55, 0.6f}, {0.0, 0, 60, 0.75f}, {0.0, 0, 64, 0.6f},
        {1.0, 1, 48, 0}, {1.0, 1, 55, 0}, {1.0, 1, 60, 0}, {1.0, 1, 64, 0},
        {1.2, 2, 0, 1.0f}, {1.2, 0, 67, 0.5f}, {1.35, 1, 67, 0}, {1.4, 0, 72, 0.9f}, {1.55, 1, 72, 0},
        {1.7, 2, 0, 0.0f}, {1.8, 2, 0, 1.0f},
    };
    for (int i = 0; i < 16; ++i) {
        const double t = 1.8 + 0.04 * i;
        events.push_back({t, 0, 50 + 3 * i, 0.3f + 0.6f * static_cast<float>(i % 7) / 6.0f});
        events.push_back({t + 0.03, 1, 50 + 3 * i, 0});
    }
    events.push_back({2.6, 2, 0, 0.0f});
    bool drums = false;
    for (int32_t part = 0; part < hk::kNumKeyboardParts; ++part) {
        drums = drums || engine.partStatus(part).instrument == HK_INSTRUMENT_DRUMS;
    }
    if (drums) {
        for (const int note : {36, 38, 42, 51, 49}) {  // the phrase sits above the kit's main drums
            events.push_back({2.7, 0, note, 0.8f});
            events.push_back({2.8, 1, note, 0});
        }
    }

    const auto blocks = static_cast<size_t>(kPhraseSeconds * kFs / hk::kBlockSize);
    std::vector<float> l(hk::kBlockSize), r(hk::kBlockSize);
    out.samples.clear();
    out.samples.reserve(blocks * hk::kBlockSize * 2);
    for (size_t b = 0; b < blocks; ++b) {
        const double from = static_cast<double>(b) * hk::kBlockSize / kFs;
        const double to = from + hk::kBlockSize / kFs;
        for (const Event& e : events) {
            if (e.t < from || e.t >= to) continue;
            if (e.type == 0) engine.noteOn(e.note, e.value);
            else if (e.type == 1) engine.noteOff(e.note);
            else engine.setPedal(hk::Pedal::Sustain, e.value);
        }
        engine.render(l.data(), r.data(), hk::kBlockSize);
        out.samples.insert(out.samples.end(), l.begin(), l.end());
        out.samples.insert(out.samples.end(), r.begin(), r.end());
    }
}

/** Renders one setting. Returns false if a value did not read back. */
bool render(const InstrumentContext& instrument, int32_t part, const Overrides& overrides, ParamId id, float* value,
            Audio& out, float* heard) {
    hk::Engine engine(kFs, hk::kBlockSize);
    const int32_t preset = hk::findPreset(instrument.preset);
    hk::ParameterStore* store = &engine.params();
    if (part == HK_PART_MAIN) {
        engine.applyPreset(preset);
    } else {
        engine.applyPartPreset(part, preset);
        hk::PartSettings main = engine.partSettings(HK_PART_MAIN);
        main.levelDb = -60.0f;
        engine.setPart(HK_PART_MAIN, main);
        hk::PartSettings settings = engine.partSettings(part);
        settings.enabled = true;
        settings.keyLow = HK_FIRST_KEY;
        settings.keyHigh = HK_LAST_KEY;
        settings.lowNotePriority = false;
        settings.receivePedals = true;
        engine.setPart(part, settings);
        store = engine.partParams(part);
    }
    const hk::ParamSpec& spec = hk::paramSpec(id);
    hk::ParameterStore& target = (part != HK_PART_MAIN && isShared(spec)) ? engine.params() : *store;
    for (const auto& [other, otherValue] : overrides) {
        ((part != HK_PART_MAIN && isShared(hk::paramSpec(other))) ? engine.params() : *store).set(other, otherValue);
    }
    if (value != nullptr) target.set(id, *value);
    if (heard != nullptr) *heard = target.get(id);
    engine.rebuildNow();
    playPhrase(engine, out);
    return true;
}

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

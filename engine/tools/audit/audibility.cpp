/**
 * @file audibility.cpp
 * @brief hk_audibility: can a listener hear what each control does, over its whole range and in
 *        the factory sounds?
 *
 * hk_param_audit proves each control reaches the engine (an exact null is a dead control). It
 * cannot tell an audible change from a -45 dB one, nor a change of timbre from a change of phase.
 * This tool judges renders with a listener model instead (Perception.h) and asks three questions:
 *
 *  1. **Sweep** (always): on each instrument's reference sound, with the state the control needs,
 *     the control is set to nine points across its range (every option of a choice). Each point is
 *     compared with the starting sound and with every other point. A control is
 *       - `dead` if nothing changes at all (an exact null),
 *       - `inaudible` if the samples change but a listener would not hear it,
 *       - `subtle` if the most it ever does is barely audible,
 *       - `dead-zone` if half or more of its travel sounds the same,
 *       - `same-options` if two of its options sound the same.
 *  2. **Presets** (`--presets N` or `all`): on N factory sounds per instrument, as they are, the
 *     control is set to its ends (some options of a choice). If neither is heard it is `masked` in
 *     that sound; if setting its prerequisites makes it heard, the mask is explained ("needs X").
 *     A control masked in most sounds for no stated reason does nothing where players meet it.
 *
 * With `--wav DIR`, each flagged control leaves the two settings its verdict is about as WAV files
 * (the phrase, then the held chord), so the verdict can be checked by ear.
 *
 * Usage: hk_audibility [--filter text] [--presets N|all] [--json FILE] [--csv FILE] [--wav DIR]
 * Exit code 1 if a control is dead or inaudible on the sweep.
 */
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <mutex>
#include <numeric>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "Perception.h"
#include "Sweep.h"
#include "core/Presets.h"
#include "../render/WavWriter.h"

namespace {

using namespace hk::audit;
using hk::ParamId;

constexpr double kSeconds = kPhraseSeconds + 1.5;  ///< The phrase and 1.5 s of its tail (releases, rooms).
constexpr double kHeldSeconds = 3.0;               ///< The held chord: 2.5 s held, 0.5 s of release.
constexpr int kSweepPoints = 9;
const Thresholds kThresholds{};
std::string gWavDir;  ///< Where flagged controls leave their renders; empty for none.

std::vector<std::string> choiceLabels(const hk::ParamSpec& spec) {
    std::vector<std::string> labels;
    if (spec.choices == nullptr) return labels;
    std::string all = spec.choices;
    size_t start = 0;
    for (size_t bar = all.find('|'); bar != std::string::npos; bar = all.find('|', start)) {
        labels.push_back(all.substr(start, bar - start));
        start = bar + 1;
    }
    labels.push_back(all.substr(start));
    return labels;
}

bool isChoice(const hk::ParamSpec& spec) { return (spec.flags & (HK_PARAM_FLAG_CHOICE | HK_PARAM_FLAG_TOGGLE)) != 0; }

std::string formatValue(float v) {
    char text[32];
    std::snprintf(text, sizeof text, "%.4g", static_cast<double>(v));
    return text;
}

struct Point {
    float value;
    std::string label;
};

std::string labelFor(const hk::ParamSpec& spec, float value) {
    if (isChoice(spec)) {
        const auto labels = choiceLabels(spec);
        const auto i = static_cast<size_t>(std::lround(value - spec.minValue));
        if (spec.flags & HK_PARAM_FLAG_TOGGLE) return value > 0.5f ? "on" : "off";
        if (i < labels.size()) return labels[i];
    }
    std::string label = formatValue(value);
    if (spec.unit != nullptr && spec.unit[0] != '\0') label += std::string(" ") + spec.unit;
    return label;
}

/** Nine points across the range, on the control's own taper; every option of a choice. */
std::vector<Point> sweepPoints(const hk::ParamSpec& spec) {
    std::vector<float> values;
    if (isChoice(spec) || ((spec.flags & HK_PARAM_FLAG_INTEGER) && spec.maxValue - spec.minValue < kSweepPoints)) {
        for (float v = spec.minValue; v <= spec.maxValue + 0.5f; v += 1.0f) values.push_back(v);
    } else {
        const bool log = (spec.flags & HK_PARAM_FLAG_LOG) && spec.minValue > 0.0f;
        for (int i = 0; i < kSweepPoints; ++i) {
            const double x = static_cast<double>(i) / (kSweepPoints - 1);
            double v = log ? spec.minValue * std::pow(static_cast<double>(spec.maxValue) / spec.minValue, x)
                           : spec.minValue + x * (spec.maxValue - spec.minValue);
            if (spec.flags & HK_PARAM_FLAG_INTEGER) v = std::round(v);
            if (values.empty() || std::abs(static_cast<float>(v) - values.back()) > 1e-6f) values.push_back(static_cast<float>(v));
        }
    }
    std::vector<Point> points;
    for (float v : values) points.push_back({v, labelFor(spec, v)});
    return points;
}

/** Values to try on a factory sound: the ends, or a spread of options. */
std::vector<float> presetProbes(const hk::ParamSpec& spec, float current) {
    std::vector<float> candidates;
    if (isChoice(spec)) {
        const int count = static_cast<int>(std::lround(spec.maxValue - spec.minValue)) + 1;
        const int take = std::min(count, 5);
        for (int i = 0; i < take; ++i) {
            candidates.push_back(spec.minValue + std::round(static_cast<float>(i) * (count - 1) / std::max(take - 1, 1)));
        }
    } else {
        candidates = {spec.minValue, spec.maxValue};
    }
    std::vector<float> probes;
    for (float v : candidates) {
        if (std::abs(v - current) > 1e-6f * std::max(1.0f, std::abs(current)) &&
            std::find(probes.begin(), probes.end(), v) == probes.end()) {
            probes.push_back(v);
        }
    }
    return probes;
}

/** These need other parts or the wheel, which neither audit sets up; hk_tests covers them. */
bool excluded(ParamId id) {
    return id == ParamId::ParticleFreeze || id == ParamId::ParticleRegion || id == ParamId::BendRange;
}

/** One setting, heard on both stimuli. */
struct Heard {
    Portrait phrase, held;
};

/** Renders one setting on both stimuli. `preset` < 0 means the instrument's reference sound. */
Heard hear(const InstrumentContext* instrument, int32_t preset, const Overrides& overrides, ParamId id, float* value,
           float* heard) {
    Heard h;
    Audio audio;
    for (const Stimulus stimulus : {Stimulus::Phrase, Stimulus::Held}) {
        const double seconds = stimulus == Stimulus::Phrase ? kSeconds : kHeldSeconds;
        if (instrument != nullptr) render(*instrument, HK_PART_MAIN, overrides, id, value, audio, heard, seconds, stimulus);
        else renderPreset(preset, HK_PART_MAIN, overrides, id, value, audio, heard, seconds, stimulus);
        (stimulus == Stimulus::Phrase ? h.phrase : h.held) = portray(audio);
    }
    return h;
}

Difference judge(const Heard& a, const Heard& b) {
    return combine(compare(a.phrase, b.phrase, kThresholds), compare(a.held, b.held, kThresholds), kThresholds);
}

std::string jsonString(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '"' || c == '\\') out += '\\';
        if (static_cast<unsigned char>(c) < 0x20) continue;
        out += c;
    }
    return out + "\"";
}

std::string jsonNumber(double v) {
    if (!std::isfinite(v)) return "null";
    char text[32];
    std::snprintf(text, sizeof text, "%.3f", v);
    return text;
}

std::string jsonDifference(const Difference& d) {
    return "{\"score\":" + jsonNumber(d.score) + ",\"strongest\":" + jsonString(d.strongest) +
           ",\"level\":" + jsonNumber(d.level) + ",\"timbre\":" + jsonNumber(d.timbre) + ",\"time\":" + jsonNumber(d.time) +
           ",\"width\":" + jsonNumber(d.width) + ",\"texture\":" + jsonNumber(d.texture) + ",\"pitch\":" + jsonNumber(d.pitch) + ",\"motion\":" + jsonNumber(d.motion) +
           ",\"brightness\":" + jsonNumber(d.brightness) + ",\"nullDb\":" + jsonNumber(d.nullDb) + "}";
}

/** What a change sounds like, in a few words. */
std::string describe(const Difference& d) {
    std::string words;
    char text[64];
    if (std::abs(d.level) >= 0.5f) {
        std::snprintf(text, sizeof text, "%+.1f dB", static_cast<double>(d.level));
        words += text;
    }
    if (std::abs(d.brightness) >= 3.0f) {
        std::snprintf(text, sizeof text, "%s%.0f%% %s", words.empty() ? "" : ", ", std::abs(static_cast<double>(d.brightness)),
                      d.brightness > 0 ? "brighter" : "darker");
        words += text;
    }
    std::snprintf(text, sizeof text, "%sscore %.1f (%s)", words.empty() ? "" : ", ", static_cast<double>(d.score), d.strongest);
    return words + text;
}

/** A label as part of a file name. */
std::string fileSafe(const std::string& text) {
    std::string out;
    for (char c : text) out += std::isalnum(static_cast<unsigned char>(c)) || c == '.' || c == '-' ? c : '_';
    return out;
}

/** Writes one setting as heard: the phrase, a breath, then the held chord. Returns the file name. */
std::string writeHeard(const Heard& heard, const std::string& name) {
    std::vector<float> left, right;
    for (const Portrait* portrait : {&heard.phrase, &heard.held}) {
        const std::vector<float>& samples = portrait->samples;
        for (size_t b = 0; b + 2 * hk::kBlockSize <= samples.size(); b += 2 * hk::kBlockSize) {
            left.insert(left.end(), samples.begin() + static_cast<long>(b), samples.begin() + static_cast<long>(b + hk::kBlockSize));
            right.insert(right.end(), samples.begin() + static_cast<long>(b + hk::kBlockSize),
                         samples.begin() + static_cast<long>(b + 2 * hk::kBlockSize));
        }
        left.resize(left.size() + static_cast<size_t>(0.4 * kFs), 0.0f);
        right.resize(right.size() + static_cast<size_t>(0.4 * kFs), 0.0f);
    }
    const std::string file = fileSafe(name) + ".wav";
    hk::tools::writeWav(gWavDir + "/" + file, left, right, static_cast<int>(kFs), hk::tools::WavFormat::Pcm24);
    return file;
}

// ---------------------------------------------------------------------------------------------
// Sweep

struct SweepJob {
    int32_t index;
    const InstrumentContext* instrument;
};

struct SweepResult {
    std::string id, name, group, instrument, status, detail, json;
    std::vector<std::string> flags;
};

int severity(const std::string& status) {
    static const char* order[] = {"dead", "inaudible", "subtle", "dead-zone", "same-options", "ok"};
    for (int i = 0; i < 6; ++i) {
        if (status == order[i]) return i;
    }
    return 6;
}

SweepResult sweep(const SweepJob& job) {
    const hk::ParamSpec& spec = hk::paramTable()[static_cast<size_t>(job.index)];
    const auto id = static_cast<ParamId>(job.index);
    SweepResult result{spec.id, spec.name, spec.group, job.instrument->name, "ok", "", "", {}};

    const Overrides overrides = prerequisites(id, job.instrument->mask);
    float current = 0.0f;
    const Heard base = hear(job.instrument, -1, overrides, id, nullptr, &current);

    const std::vector<Point> points = sweepPoints(spec);
    std::vector<Heard> heards;
    for (const Point& point : points) {
        float value = point.value, heard = 0.0f;
        heards.push_back(hear(job.instrument, -1, overrides, id, &value, &heard));
    }
    const size_t n = points.size();
    std::vector<Difference> fromBase(n);
    std::vector<std::vector<Difference>> pair(n, std::vector<Difference>(n));
    for (size_t i = 0; i < n; ++i) {
        fromBase[i] = judge(base, heards[i]);
        for (size_t j = i + 1; j < n; ++j) pair[i][j] = judge(heards[i], heards[j]);
    }

    // The largest change anywhere in the range, and whether any sample changed at all.
    Difference widest;
    bool anySample = false;
    const auto consider = [&](const Difference& d) {
        if (d.score > widest.score) widest = d;
        anySample = anySample || d.nullDb > -100.0f;
    };
    for (const Difference& d : fromBase) consider(d);
    for (size_t i = 0; i < n; ++i) {
        for (size_t j = i + 1; j < n; ++j) consider(pair[i][j]);
    }

    size_t listenA = 0, listenB = n - 1;  // the settings the verdict is about
    if (!anySample) {
        result.flags.push_back("dead");
        result.detail = "no sample changes anywhere in its range";
    } else if (widest.score < 1.0f) {
        result.flags.push_back("inaudible");
        float loudestNull = -330.0f;
        for (const Difference& d : fromBase) loudestNull = std::max(loudestNull, d.nullDb);
        char text[160];
        std::snprintf(text, sizeof text, "largest change %s; samples differ by up to %.0f dB%s", describe(widest).c_str(),
                      static_cast<double>(loudestNull), loudestNull > -30.0f ? " (phase or timing only)" : "");
        result.detail = text;
    } else {
        if (widest.score < 2.0f) {
            result.flags.push_back("subtle");
            result.detail = "at most " + describe(widest);
        }
        if (isChoice(spec)) {
            // Options a listener cannot tell apart.
            std::vector<size_t> group(n);
            std::iota(group.begin(), group.end(), 0);
            const std::function<size_t(size_t)> root = [&](size_t i) { return group[i] == i ? i : group[i] = root(group[i]); };
            for (size_t i = 0; i < n; ++i) {
                for (size_t j = i + 1; j < n; ++j) {
                    if (pair[i][j].score < 1.0f) group[root(j)] = root(i);
                }
            }
            std::map<size_t, std::vector<size_t>> groups;
            for (size_t i = 0; i < n; ++i) groups[root(i)].push_back(i);
            std::string same;
            const bool subtle = !result.flags.empty();  // then the range's ends are the ones to hear
            bool picked = false;
            for (const auto& [r, members] : groups) {
                if (members.size() < 2) continue;
                if (!subtle && !picked) {
                    listenA = members[0];
                    listenB = members[1];
                    picked = true;
                }
                std::string names;
                for (size_t m : members) names += (names.empty() ? "" : " = ") + points[m].label;
                same += (same.empty() ? "" : "; ") + names;
            }
            if (!same.empty()) {
                result.flags.push_back("same-options");
                result.detail += (result.detail.empty() ? "" : "; ") + std::string("sound the same: ") + same;
            }
        } else if (n >= 5) {
            // The longest stretch of travel in which every point sounds like every other.
            size_t bestFrom = 0, bestTo = 0;
            for (size_t i = 0; i < n; ++i) {
                size_t j = i;
                while (j + 1 < n) {
                    bool same = true;
                    for (size_t k = i; k <= j && same; ++k) same = pair[k][j + 1].score < 1.0f;
                    if (!same) break;
                    ++j;
                }
                if (j - i > bestTo - bestFrom) {
                    bestFrom = i;
                    bestTo = j;
                }
            }
            const double span = static_cast<double>(bestTo - bestFrom) / static_cast<double>(n - 1);
            if (span >= 0.5) {
                if (result.flags.empty()) {
                    listenA = bestFrom;
                    listenB = bestTo;
                }
                result.flags.push_back("dead-zone");
                char text[200];
                std::snprintf(text, sizeof text, "%.0f%% of its travel sounds the same: %s to %s", 100.0 * span,
                              points[bestFrom].label.c_str(), points[bestTo].label.c_str());
                result.detail += (result.detail.empty() ? "" : "; ") + std::string(text);
            }
        }
        if (result.detail.empty()) result.detail = "at most " + describe(widest);
    }
    for (const std::string& flag : result.flags) {
        if (severity(flag) < severity(result.status)) result.status = flag;
    }
    std::string listen;
    if (!gWavDir.empty() && result.status != "ok" && result.status != "dead" && n >= 2) {
        const std::string stem = std::string(spec.id) + "_" + job.instrument->name + "_";
        listen = "[" + jsonString(writeHeard(heards[listenA], stem + "A_" + points[listenA].label)) + "," +
                 jsonString(writeHeard(heards[listenB], stem + "B_" + points[listenB].label)) + "]";
    }

    // The record for the report.
    std::string json = "{\"param\":" + jsonString(spec.id) + ",\"name\":" + jsonString(spec.name) +
                       ",\"group\":" + jsonString(spec.group) + ",\"instrument\":" + jsonString(job.instrument->name) +
                       ",\"preset\":" + jsonString(job.instrument->preset) + ",\"choice\":" + (isChoice(spec) ? "true" : "false") +
                       ",\"status\":" + jsonString(result.status) + ",\"detail\":" + jsonString(result.detail) + ",\"flags\":[";
    for (size_t i = 0; i < result.flags.size(); ++i) json += (i ? "," : "") + jsonString(result.flags[i]);
    json += "],\"current\":" + jsonNumber(current) + ",\"currentLabel\":" + jsonString(labelFor(spec, current));
    json += ",\"prerequisites\":[";
    for (size_t i = 0; i < overrides.size(); ++i) {
        json += std::string(i ? "," : "") + "{\"param\":" + jsonString(hk::paramSpec(overrides[i].first).id) +
                ",\"value\":" + jsonNumber(overrides[i].second) + "}";
    }
    json += "],\"widest\":" + jsonDifference(widest) + ",\"listen\":" + (listen.empty() ? "null" : listen) + ",\"points\":[";
    for (size_t i = 0; i < n; ++i) {
        json += std::string(i ? "," : "") + "{\"value\":" + jsonNumber(points[i].value) + ",\"label\":" + jsonString(points[i].label) +
                ",\"fromStart\":" + jsonDifference(fromBase[i]) + ",\"fromFirst\":" +
                (i == 0 ? std::string("{\"score\":0}") : jsonDifference(pair[0][i])) + "}";
    }
    json += "],\"pairs\":[";
    for (size_t i = 0; i < n; ++i) {
        json += std::string(i ? "," : "") + "[";
        for (size_t j = 0; j < n; ++j) {
            const float s = i == j ? 0.0f : (i < j ? pair[i][j].score : pair[j][i].score);
            json += (j ? "," : "") + jsonNumber(s);
        }
        json += "]";
    }
    result.json = json + "]}";
    return result;
}

// ---------------------------------------------------------------------------------------------
// Presets

struct PresetResult {
    int32_t param = 0;
    bool tested = false, masked = false, explained = false;
    std::string because;  ///< The prerequisites that made it heard.
    float best = 0.0f;
};

PresetResult tryOnPreset(int32_t preset, const Heard& base, int32_t index, float current) {
    const hk::ParamSpec& spec = hk::paramTable()[static_cast<size_t>(index)];
    const auto id = static_cast<ParamId>(index);
    PresetResult r{index};
    const std::vector<float> probes = presetProbes(spec, current);
    if (probes.empty()) return r;
    r.tested = true;
    for (float value : probes) {
        float v = value, heard = 0.0f;
        r.best = std::max(r.best, judge(base, hear(nullptr, preset, {}, id, &v, &heard)).score);
        if (r.best >= 1.0f) return r;
    }
    r.masked = true;

    // Does the state it needs bring it back?
    const uint32_t mask = 1u << static_cast<uint32_t>(hk::factoryPresets()[static_cast<size_t>(preset)].instrument);
    const Overrides needs = prerequisites(id, mask);
    if (needs.empty()) return r;
    const Heard primed = hear(nullptr, preset, needs, id, nullptr, nullptr);
    for (float value : probes) {
        float v = value, heard = 0.0f;
        if (judge(primed, hear(nullptr, preset, needs, id, &v, &heard)).score >= 1.0f) {
            r.explained = true;
            for (const auto& [other, otherValue] : needs) {
                r.because += (r.because.empty() ? "" : ", ") + std::string(hk::paramSpec(other).id);
            }
            return r;
        }
    }
    return r;
}

template <typename Job, typename Fn>
void runParallel(std::vector<Job>& jobs, Fn&& fn, const char* what) {
    std::atomic<size_t> next{0}, done{0};
    std::mutex printMutex;
    const unsigned workers = std::max(2u, std::thread::hardware_concurrency() - 1);
    std::vector<std::thread> threads;
    for (unsigned t = 0; t < workers; ++t) {
        threads.emplace_back([&] {
            for (size_t i = next++; i < jobs.size(); i = next++) {
                fn(jobs[i]);
                const size_t finished = ++done;
                if (finished % 50 == 0 || finished == jobs.size()) {
                    const std::lock_guard<std::mutex> lock(printMutex);
                    std::fprintf(stderr, "  %s: %zu of %zu\n", what, finished, jobs.size());
                }
            }
        });
    }
    for (std::thread& thread : threads) thread.join();
}

}  // namespace

int main(int argc, char** argv) {
    std::string filter, jsonPath, csvPath;
    int presetsPerInstrument = 0;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        if (a == "--filter" && i + 1 < argc) filter = argv[++i];
        else if (a == "--json" && i + 1 < argc) jsonPath = argv[++i];
        else if (a == "--csv" && i + 1 < argc) csvPath = argv[++i];
        else if (a == "--wav" && i + 1 < argc) gWavDir = argv[++i];
        else if (a == "--presets" && i + 1 < argc) {
            const std::string v = argv[++i];
            presetsPerInstrument = v == "all" ? 100000 : std::max(0, std::atoi(v.c_str()));
        } else {
            std::fprintf(stderr, "usage: hk_audibility [--filter text] [--presets N|all] [--json FILE] [--csv FILE] [--wav DIR]\n");
            return 2;
        }
    }
    const auto wanted = [&](int32_t i) {
        const hk::ParamSpec& spec = hk::paramTable()[static_cast<size_t>(i)];
        if (spec.flags & HK_PARAM_FLAG_HIDDEN) return false;
        if (excluded(static_cast<ParamId>(i))) return false;
        return filter.empty() || std::string(spec.id).find(filter) != std::string::npos;
    };

    // 1. The sweep.
    std::vector<SweepJob> jobs;
    for (int32_t i = 0; i < hk::kParamCount; ++i) {
        if (!wanted(i)) continue;
        const hk::ParamSpec& spec = hk::paramTable()[static_cast<size_t>(i)];
        for (const InstrumentContext& instrument : kInstruments) {
            if (spec.instruments & instrument.mask) {
                jobs.push_back({i, &instrument});
                if (isShared(spec) && spec.instruments == hk::kMaskAll) break;  // one is enough
            }
        }
    }
    std::vector<SweepResult> results(jobs.size());
    std::vector<size_t> order(jobs.size());
    std::iota(order.begin(), order.end(), 0);
    runParallel(order, [&](size_t i) { results[i] = sweep(jobs[i]); }, "sweep");

    std::map<std::string, int> counts;
    for (const SweepResult& r : results) ++counts[r.status];
    std::vector<const SweepResult*> sorted;
    for (const SweepResult& r : results) sorted.push_back(&r);
    std::stable_sort(sorted.begin(), sorted.end(), [](const SweepResult* a, const SweepResult* b) {
        return severity(a->status) < severity(b->status);
    });
    for (const SweepResult* r : sorted) {
        if (r->status != "ok") std::printf("%-12s %-24s %-10s %s\n", r->status.c_str(), r->id.c_str(), r->instrument.c_str(), r->detail.c_str());
    }
    std::printf("\nSweep: %zu controls:", results.size());
    for (const char* s : {"ok", "same-options", "dead-zone", "subtle", "inaudible", "dead"}) std::printf(" %d %s,", counts[s], s);
    std::printf("\n");

    // 2. The factory sounds.
    struct Masking {
        int tested = 0;
        std::vector<std::string> masked, explained;
    };
    std::map<std::pair<int32_t, int32_t>, Masking> masking;  // (param, hk_instrument)
    std::vector<int32_t> chosen;
    if (presetsPerInstrument > 0) {
        const auto presets = hk::factoryPresets();
        for (int32_t instrument = 0; instrument < HK_INSTRUMENT_COUNT; ++instrument) {
            std::vector<int32_t> candidates;
            for (size_t p = 0; p < presets.size(); ++p) {
                if (presets[p].instrument == instrument && presets[p].layers.empty()) candidates.push_back(static_cast<int32_t>(p));
            }
            const size_t take = std::min<size_t>(candidates.size(), static_cast<size_t>(presetsPerInstrument));
            for (size_t k = 0; k < take; ++k) {
                const size_t at = take == 1 ? 0 : k * (candidates.size() - 1) / (take - 1);
                chosen.push_back(candidates[at]);
            }
        }
        std::fprintf(stderr, "Presets: %zu factory sounds\n", chosen.size());
        size_t count = 0;
        for (const int32_t preset : chosen) {
            const hk::Preset& info = presets[static_cast<size_t>(preset)];
            const uint32_t mask = 1u << static_cast<uint32_t>(info.instrument);
            float unused = 0.0f;
            const Heard base = hear(nullptr, preset, {}, ParamId::Volume, nullptr, &unused);
            // Each control's value in this sound, read from a store with the preset applied.
            hk::ParameterStore store;
            hk::applyPreset(store, preset);
            std::vector<int32_t> params;
            for (int32_t i = 0; i < hk::kParamCount; ++i) {
                if (wanted(i) && (hk::paramTable()[static_cast<size_t>(i)].instruments & mask)) params.push_back(i);
            }
            std::vector<PresetResult> found(params.size());
            std::vector<size_t> idx(params.size());
            std::iota(idx.begin(), idx.end(), 0);
            std::fprintf(stderr, "  [%zu/%zu] %s\n", ++count, chosen.size(), info.name);
            runParallel(idx, [&](size_t k) {
                found[k] = tryOnPreset(preset, base, params[k], store.get(static_cast<ParamId>(params[k])));
            }, info.name);
            for (const PresetResult& r : found) {
                if (!r.tested) continue;
                Masking& m = masking[{r.param, info.instrument}];
                ++m.tested;
                if (r.masked && r.explained) m.explained.push_back(std::string(info.name) + " (needs " + r.because + ")");
                else if (r.masked) m.masked.push_back(info.name);
            }
        }
        static const char* names[] = {"acoustic", "electric", "organ", "synth", "particles", "modal", "guitar", "drums"};
        std::printf("\nPresets: controls that do nothing in half or more of the sounds they were tried on\n");
        for (const auto& [key, m] : masking) {
            if (m.tested > 0 && 2 * static_cast<int>(m.masked.size()) >= m.tested) {
                std::printf("masked       %-24s %-10s in %zu of %d sounds\n", hk::paramTable()[static_cast<size_t>(key.first)].id,
                            names[key.second], m.masked.size(), m.tested);
            }
        }
    }

    if (!jsonPath.empty()) {
        if (FILE* file = std::fopen(jsonPath.c_str(), "w")) {
            std::fprintf(file, "{\"thresholds\":{\"level\":%g,\"timbre\":%g,\"time\":%g,\"width\":%g,\"texture\":%g,\"pitch\":%g,\"motion\":%g},\"seconds\":%g,\n",
                         static_cast<double>(kThresholds.level), static_cast<double>(kThresholds.timbre),
                         static_cast<double>(kThresholds.time), static_cast<double>(kThresholds.width),
                         static_cast<double>(kThresholds.texture), static_cast<double>(kThresholds.pitch),
                         static_cast<double>(kThresholds.motion), kSeconds);
            std::fprintf(file, "\"sweeps\":[\n");
            for (size_t i = 0; i < results.size(); ++i) std::fprintf(file, "%s%s\n", i ? "," : "", results[i].json.c_str());
            std::fprintf(file, "],\n\"presetsTried\":[");
            for (size_t i = 0; i < chosen.size(); ++i) {
                std::fprintf(file, "%s%s", i ? "," : "", jsonString(hk::factoryPresets()[static_cast<size_t>(chosen[i])].name).c_str());
            }
            std::fprintf(file, "],\n\"masking\":[\n");
            static const char* names[] = {"acoustic", "electric", "organ", "synth", "particles", "modal", "guitar", "drums"};
            bool first = true;
            for (const auto& [key, m] : masking) {
                std::string masked, explained;
                for (const auto& s : m.masked) masked += (masked.empty() ? "" : ",") + jsonString(s);
                for (const auto& s : m.explained) explained += (explained.empty() ? "" : ",") + jsonString(s);
                std::fprintf(file, "%s{\"param\":%s,\"instrument\":\"%s\",\"tested\":%d,\"masked\":[%s],\"explained\":[%s]}\n",
                             first ? "" : ",", jsonString(hk::paramTable()[static_cast<size_t>(key.first)].id).c_str(),
                             names[key.second], m.tested, masked.c_str(), explained.c_str());
                first = false;
            }
            std::fprintf(file, "]}\n");
            std::fclose(file);
        }
    }
    if (!csvPath.empty()) {
        if (FILE* file = std::fopen(csvPath.c_str(), "w")) {
            std::fprintf(file, "status,parameter,group,instrument,detail\n");
            for (const SweepResult& r : results) {
                std::fprintf(file, "%s,%s,%s,%s,\"%s\"\n", r.status.c_str(), r.id.c_str(), r.group.c_str(), r.instrument.c_str(),
                             r.detail.c_str());
            }
            std::fclose(file);
        }
    }
    return counts["dead"] + counts["inaudible"] > 0 ? 1 : 0;
}

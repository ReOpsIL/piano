/**
 * @file main.cpp
 * @brief hk_render — offline renderer for listening tests and calibration.
 *
 * Renders notes, chords or short sequences through the full engine (same
 * code path as the app) and writes a WAV file. With --info it prints the
 * physical design and model statistics of each played key.
 *
 * Examples:
 *   hk_render --out c4.wav --notes 60:0.7
 *   hk_render --out chord.wav --notes 48:0.6,55:0.6,64:0.7 --hold 4 --tail 3 --pedal
 *   hk_render --out run.wav --seq "0:60:0.6:0.3,0.25:64:0.6:0.3,0.5:67:0.7:1.5"
 *   hk_render --out band.wav --band "Swing Comp" --chart "Dm7 | G7 | Cmaj7 | Cmaj7" --bars 8
 *   hk_render --out dry.wav --notes 33:1 --preset Anechoic --param soundboard_body=0 --info
 *   hk_render --out v.wav --notes 60:0.7 --voice hardness=60:0.5:4 --voice level=60:-0.2
 */
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>
#include <vector>

#include "WavWriter.h"
#include "core/Engine.h"
#include "core/Parameters.h"
#include "core/Presets.h"
#include "model/Hammer.h"

namespace {

struct NoteEvent {
    double time = 0.0;
    int midi = 60;
    float velocity = 0.7f;
    double duration = 3.0;
};

struct Options {
    std::string out;
    int sampleRate = 48000;
    std::vector<NoteEvent> notes;
    double hold = 3.0;
    double tail = 2.0;
    bool pedal = false;
    bool info = false;
    bool pcm24 = false;
    std::string preset;
    std::vector<std::pair<std::string, float>> params;
    /// Key voicing: quantity id, MIDI note, amount (-1 ... 1), reach in semitones.
    struct Voice {
        std::string id;
        int midi = 60;
        float amount = 0.0f;
        float reach = 0.0f;
    };
    std::vector<Voice> voices;
    std::string band, chart, guitar, bass, drums, keys;  ///< A style, a chart or a progression's name, and the patches.
    int bars = 0, key = 0, countIn = 0;
    uint32_t mute = 0;
    float tempo = 0.0f, busy = 0.5f, guitarDb = -6.0f, bassDb = 0.0f, keysDb = -3.0f;
    std::string lead;                   ///< "two" or "line": a soloist on the keys part.
    int choruses = 0;                   ///< Times round before the band ends itself, 0 to stop after --bars.
    bool intro = false, tag = false;
    std::string dream;                  ///< A dream's mood.
    double length = 180.0;              ///< Seconds of a dream to render.
    float density = 0.5f, timer = 0.0f, a4 = 440.0f, beat = 0.0f;
    uint32_t seed = 1;
};

void usage() {
    std::fprintf(stderr,
                 "usage: hk_render --out FILE.wav [--sr HZ] (--notes M:V[,M:V..] | --seq T:M:V:D[,..])\n"
                 "                 [--hold SEC] [--tail SEC] [--pedal] [--preset NAME|INDEX]\n"
                 "                 [--param ID=VALUE]... [--voice ID=MIDI:AMOUNT[:REACH]]... [--pcm24] [--info]\n"
                 "       hk_render --out FILE.wav --band STYLE [--chart TEXT|NAME] [--bars N] [--tempo BPM] [--key N]\n"
                 "                 [--busy 0..1] [--guitar PATCH] [--bass PATCH] [--guitar-db DB] [--bass-db DB]\n"
                 "                 [--keys PATCH] [--keys-db DB] [--lead two|line] [--seed N] [--choruses N] [--intro] [--tag]\n"
                 "       hk_render --out FILE.wav --dream MOOD [--length SEC] [--key N] [--density 0..1]\n"
                 "                 [--seed N] [--timer MIN] [--a4 HZ] [--beat HZ]\n");
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> parts;
    std::stringstream ss(s);
    std::string item;
    while (std::getline(ss, item, sep)) {
        if (!item.empty()) parts.push_back(item);
    }
    return parts;
}

bool parseArgs(int argc, char** argv, Options& o) {
    std::vector<std::string> chord;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : std::string(); };
        if (a == "--out") o.out = next();
        else if (a == "--sr") o.sampleRate = std::atoi(next().c_str());
        else if (a == "--notes") chord = split(next(), ',');
        else if (a == "--seq") {
            for (const std::string& ev : split(next(), ',')) {
                const auto f = split(ev, ':');
                if (f.size() != 4) return false;
                o.notes.push_back({std::atof(f[0].c_str()), std::atoi(f[1].c_str()),
                                   static_cast<float>(std::atof(f[2].c_str())), std::atof(f[3].c_str())});
            }
        } else if (a == "--hold") o.hold = std::atof(next().c_str());
        else if (a == "--tail") o.tail = std::atof(next().c_str());
        else if (a == "--pedal") o.pedal = true;
        else if (a == "--info") o.info = true;
        else if (a == "--pcm24") o.pcm24 = true;
        else if (a == "--preset") o.preset = next();
        else if (a == "--band") o.band = next();
        else if (a == "--chart") o.chart = next();
        else if (a == "--bars") o.bars = std::atoi(next().c_str());
        else if (a == "--tempo") o.tempo = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--key") o.key = std::atoi(next().c_str());
        else if (a == "--dream") o.dream = next();
        else if (a == "--length") o.length = std::atof(next().c_str());
        else if (a == "--density") o.density = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--seed") o.seed = static_cast<uint32_t>(std::strtoul(next().c_str(), nullptr, 10));
        else if (a == "--a4") o.a4 = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--beat") o.beat = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--timer") o.timer = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--busy") o.busy = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--guitar") o.guitar = next();
        else if (a == "--bass") o.bass = next();
        else if (a == "--drums") o.drums = next();
        else if (a == "--keys") o.keys = next();
        else if (a == "--lead") o.lead = next();
        else if (a == "--choruses") o.choruses = std::atoi(next().c_str());
        else if (a == "--intro") o.intro = true;
        else if (a == "--tag") o.tag = true;
        else if (a == "--mute") o.mute = static_cast<uint32_t>(std::atoi(next().c_str()));
        else if (a == "--count-in") o.countIn = std::atoi(next().c_str());
        else if (a == "--guitar-db") o.guitarDb = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--bass-db") o.bassDb = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--keys-db") o.keysDb = static_cast<float>(std::atof(next().c_str()));
        else if (a == "--param") {
            const std::string kv = next();
            const auto eq = kv.find('=');
            if (eq == std::string::npos) return false;
            o.params.emplace_back(kv.substr(0, eq), static_cast<float>(std::atof(kv.c_str() + eq + 1)));
        } else if (a == "--voice") {
            const std::string kv = next();
            const auto eq = kv.find('=');
            if (eq == std::string::npos) return false;
            const auto f = split(kv.substr(eq + 1), ':');
            if (f.size() < 2) return false;
            Options::Voice v;
            v.id = kv.substr(0, eq);
            v.midi = std::atoi(f[0].c_str());
            v.amount = static_cast<float>(std::atof(f[1].c_str()));
            v.reach = f.size() > 2 ? static_cast<float>(std::atof(f[2].c_str())) : 0.0f;
            o.voices.push_back(v);
        } else {
            return false;
        }
    }
    for (const std::string& c : chord) {
        const auto f = split(c, ':');
        NoteEvent e;
        e.midi = std::atoi(f[0].c_str());
        e.velocity = f.size() > 1 ? static_cast<float>(std::atof(f[1].c_str())) : 0.7f;
        e.duration = o.hold;
        o.notes.push_back(e);
    }
    return !o.out.empty() && (!o.notes.empty() || !o.band.empty() || !o.dream.empty());
}

int presetIndex(const std::string& name) {
    const auto presets = hk::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        if (name == presets[i].name) return static_cast<int>(i);
    }
    char* end = nullptr;
    const long idx = std::strtol(name.c_str(), &end, 10);
    return (end && *end == '\0') ? static_cast<int>(idx) : -1;
}

void printKeyInfo(hk::Engine& engine, const NoteEvent& note) {
    const int index = note.midi - 21;
    if (index < 0 || index > 87) return;
    const hk::KeyModel& m = engine.currentModels().keys[static_cast<size_t>(index)];
    const hk::KeyDesign& d = m.design;
    std::printf("key %d (midi %d): target %.3f Hz, f0 %.3f Hz, B %.2e, strings %d, L %.3f m, T %.0f N, "
                "mu %.4f kg/m, Z %.2f kg/s, strike %.3f\n",
                d.index, d.midi, d.targetHz, d.f0, d.inharmonicity, d.stringCount, d.lengthM, d.tensionN,
                d.densityKgM, d.impedance, d.strikeRatio);
    std::printf("  modes %d (partials %d), sympathetic modes %d, T60 partial1 prompt %.2f s / aftersound %.2f s\n",
                m.strings.count, m.partialCount, m.sympathetic.count, m.promptT60, m.aftersoundT60);

    hk::HammerSimulator sim(engine.sampleRate());
    hk::HammerStrike strike;
    strike.speed = hk::velocityToHammerSpeed(note.velocity, engine.params().get(hk::ParamId::VelocityCurve),
                                             engine.params().get(hk::ParamId::SoftestBlow),
                                             engine.params().get(hk::ParamId::HardestBlow));
    strike.stiffnessScale = std::pow(10.0, (engine.params().get(hk::ParamId::HammerHardness) - 0.5) * 1.6);
    strike.exponentOffset = (engine.params().get(hk::ParamId::HammerHardening) - 0.5) * 0.8;
    strike.massScale = engine.params().get(hk::ParamId::HammerMass);
    strike.struckStrings = d.stringCount;
    hk::ForcePulse pulse;
    sim.simulate(d, strike, pulse);
    std::printf("  hammer: mass %.1f g, p %.2f, K %.3e, v %.2f m/s -> contact %.2f ms, peak %.1f N\n",
                d.hammer.massKg * 1e3, d.hammer.exponent, d.hammer.stiffness, strike.speed, pulse.contactMs,
                pulse.peakForceN);
}

}  // namespace

int main(int argc, char** argv) {
    Options o;
    if (!parseArgs(argc, argv, o)) {
        usage();
        return 2;
    }

    hk::Engine engine(o.sampleRate, hk::kBlockSize);
    if (!o.preset.empty()) {
        const int idx = presetIndex(o.preset);
        if (!engine.applyPreset(idx)) {
            std::fprintf(stderr, "unknown preset '%s'\n", o.preset.c_str());
            return 2;
        }
    }
    for (const auto& [id, value] : o.params) {
        const int p = hk::findParam(id.c_str());
        if (p < 0) {
            std::fprintf(stderr, "unknown parameter '%s'\n", id.c_str());
            return 2;
        }
        engine.params().set(static_cast<hk::ParamId>(p), value);
    }
    // Each --voice adds a raised-cosine bell of its amount, centred on its key and REACH semitones
    // wide on either side (0 = that key alone).
    for (int32_t q = 0; q < hk::kVoicingCount; ++q) {
        std::array<float, hk::kVoicingKeys> amounts{};
        bool any = false;
        for (const Options::Voice& v : o.voices) {
            if (v.id != hk::voicingTable()[static_cast<size_t>(q)].id) continue;
            any = true;
            for (int32_t k = 0; k < hk::kVoicingKeys; ++k) {
                const float distance = std::abs(static_cast<float>(k + 21 - v.midi));
                if (distance > v.reach) continue;
                const float w = v.reach > 0.0f ? 0.5f * (1.0f + std::cos(3.14159265f * distance / (v.reach + 1.0f))) : 1.0f;
                amounts[static_cast<size_t>(k)] += v.amount * w;
            }
        }
        if (any) engine.params().setVoicing(static_cast<hk::VoicingId>(q), amounts.data(), hk::kVoicingKeys);
    }
    for (const Options::Voice& v : o.voices) {
        bool known = false;
        for (const hk::VoicingSpec& spec : hk::voicingTable()) known = known || v.id == spec.id;
        if (!known) {
            std::fprintf(stderr, "unknown voicing '%s'\n", v.id.c_str());
            return 2;
        }
    }
    engine.rebuildNow();

    if (o.info) {
        for (const NoteEvent& n : o.notes) printKeyInfo(engine, n);
    }

    double end = 0.0;
    for (const NoteEvent& n : o.notes) end = std::max(end, n.time + n.duration);
    double bandSeconds = 0.0;
    if (!o.band.empty()) {
        const auto styles = hk::bandStyles();
        int32_t style = -1;
        for (size_t i = 0; i < styles.size(); ++i) {
            if (o.band == styles[i].name) style = static_cast<int32_t>(i);
        }
        if (style < 0) {
            std::fprintf(stderr, "unknown band style '%s'\n", o.band.c_str());
            return 2;
        }
        const hk::BandStyle& info = styles[static_cast<size_t>(style)];
        std::string chart = o.chart;
        for (const hk::BandProgression& p : hk::bandProgressions()) {
            if (chart == p.name || (o.chart.empty() && std::string_view(p.name) == info.progression)) {
                chart = p.chart;
                break;
            }
        }
        if (!engine.setBandChart(chart, o.key)) {
            std::fprintf(stderr, "cannot read the chart '%s'\n", chart.c_str());
            return 2;
        }
        const float tempo = o.tempo > 0.0f ? o.tempo : info.tempo;
        hk::BandSettings settings;
        settings.style = style;
        settings.busy = o.busy;
        settings.muted = o.mute;
        settings.countIn = o.countIn;
        settings.lead = o.lead == "two" ? hk::LeadMode::TwoHands : o.lead == "line" ? hk::LeadMode::Line : hk::LeadMode::Off;
        if (!o.lead.empty() && settings.lead == hk::LeadMode::Off) {
            std::fprintf(stderr, "unknown lead '%s' (two or line)\n", o.lead.c_str());
            return 2;
        }
        settings.seed = o.seed;
        settings.choruses = std::max(o.choruses, 0);
        settings.intro = o.intro ? 1 : 0;
        settings.ending = o.tag ? 1 : 0;
        engine.setBandSettings(settings, tempo);
        const auto sound = [&](int32_t part, const std::string& wanted, const char* standard, float db) {
            if (!engine.applyPartPreset(part, presetIndex(wanted.empty() ? standard : wanted))) {
                std::fprintf(stderr, "unknown sound '%s'\n", wanted.c_str());
                std::exit(2);
            }
            hk::PartSettings s = engine.partSettings(part);
            s.levelDb = db;
            s.enabled = false;
            engine.setPart(part, s);
        };
        sound(HK_PART_BAND_GUITAR, o.guitar, info.guitarPreset, o.guitarDb);
        sound(HK_PART_BAND_BASS, o.bass, info.bassPreset, o.bassDb);
        sound(HK_PART_BAND_DRUMS, o.drums, info.drumPreset, -5.0f);
        sound(HK_PART_BAND_KEYS, o.keys, info.keysPreset, o.keysDb);
        engine.rebuildNow();
        engine.playBand();
        if (o.choruses > 0) {
            // The band ends itself after its choruses, through an intro and a tag if asked.
            const int32_t bars = o.choruses * engine.bandBars() + (o.intro ? 4 : 0) + (o.tag ? 8 : 0) + 2;
            end = std::max(end, bars * info.beatsPerBar * 60.0 / tempo);
        } else {
            const int32_t bars = o.bars > 0 ? o.bars : engine.bandBars();
            // Half a beat early: the next bar is worked out just before it is due.
            bandSeconds = (bars * info.beatsPerBar - 0.5) * 60.0 / tempo;
            end = std::max(end, bandSeconds + info.beatsPerBar * 2.0 * 60.0 / tempo);
        }
    }
    if (!o.dream.empty()) {
        const auto moods = hk::dreamMoods();
        int32_t mood = -1;
        for (size_t i = 0; i < moods.size(); ++i) {
            if (o.dream == moods[i].name) mood = static_cast<int32_t>(i);
        }
        if (mood < 0) {
            std::fprintf(stderr, "unknown dream mood '%s'\n", o.dream.c_str());
            return 2;
        }
        hk::DreamSettings settings;
        settings.key = o.key;
        settings.density = o.density;
        settings.minutes = o.timer;
        engine.setDreamSettings(mood, settings, o.seed, o.a4, o.beat);
        engine.playDream();
        engine.rebuildNow();
        end = std::max(end, o.length);
    }
    end += o.tail;
    const auto total = static_cast<size_t>(end * o.sampleRate);

    // Event schedule at block resolution (64 samples = 1.3 ms at 48 kHz).
    struct Scheduled { size_t frame; bool on; int midi; float vel; };
    std::vector<Scheduled> schedule;
    for (const NoteEvent& n : o.notes) {
        schedule.push_back({static_cast<size_t>(n.time * o.sampleRate), true, n.midi, n.velocity});
        schedule.push_back({static_cast<size_t>((n.time + n.duration) * o.sampleRate), false, n.midi, 0.0f});
    }
    if (o.pedal) engine.setPedal(hk::Pedal::Sustain, 1.0f);

    std::vector<float> left(total), right(total);
    const size_t block = hk::kBlockSize;
    for (size_t pos = 0; pos < total; pos += block) {
        for (const Scheduled& s : schedule) {
            if (s.frame >= pos && s.frame < pos + block) {
                if (s.on) engine.noteOn(s.midi, s.vel);
                else engine.noteOff(s.midi);
            }
        }
        if (bandSeconds > 0.0 && static_cast<double>(pos) >= bandSeconds * o.sampleRate) {
            engine.endBand();  // a last chord at the next bar
            bandSeconds = 0.0;
        }
        const auto n = static_cast<int32_t>(std::min(block, total - pos));
        engine.render(left.data() + pos, right.data() + pos, n);
    }

    float peak = 0.0f;
    for (size_t i = 0; i < total; ++i) peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
    if (!hk::tools::writeWav(o.out, left, right, o.sampleRate,
                             o.pcm24 ? hk::tools::WavFormat::Pcm24 : hk::tools::WavFormat::Float32)) {
        std::fprintf(stderr, "failed to write %s\n", o.out.c_str());
        return 1;
    }
    std::printf("wrote %s: %.2f s, peak %.1f dBFS\n", o.out.c_str(), end, 20.0 * std::log10(peak + 1e-12));
    return 0;
}

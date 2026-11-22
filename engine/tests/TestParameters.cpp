/**
 * @file TestParameters.cpp
 * @brief Every user-facing parameter must audibly change the sound, in the right direction.
 *
 * Two kinds of checks:
 *  1. Sensitivity sweep: for each visible parameter, render a phrase that exercises the
 *     relevant mechanisms (sustained chord, key releases, sustain pedal, staccato notes,
 *     a fast run) with the parameter at its default and at the far end of its range, and
 *     require the difference signal to be audible (> kMinDifferenceDb relative to the signal).
 *     The context instrument/preset is chosen so the parameter matters (e.g. percussion
 *     parameters are tested with percussion on, tremolo rate with tremolo on).
 *  2. Direction checks: physically meaningful parameters must move the right feature the
 *     right way (brighter -> higher spectral centroid, more sustain -> more late energy,
 *     A4 up -> higher pitch, drawbar 4' -> more second harmonic, ...).
 */
#include <cmath>
#include <complex>
#include <cstdio>
#include <string>
#include <vector>

#include "TestFramework.h"
#include "core/Engine.h"
#include "core/Parameters.h"
#include "core/Presets.h"
#include "hk_engine.h"
#include "instruments/organ/RotarySpeaker.h"
#include "model/KeyDesign.h"

namespace {

constexpr double kFs = 48000.0;
constexpr double kMinDifferenceDb = -50.0;  ///< Difference energy relative to the signal energy.

struct Audio {
    std::vector<float> l, r;
};

int presetIndex(const char* name) {
    const auto presets = hk::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        if (std::string(presets[i].name) == name) return static_cast<int>(i);
    }
    return -1;
}

/** Renders the test phrase with a preset and parameter overrides. Deterministic. */
Audio renderPhrase(const char* preset, const std::vector<std::pair<hk::ParamId, float>>& overrides) {
    hk::Engine engine(kFs, hk::kBlockSize);
    engine.applyPreset(presetIndex(preset));
    for (const auto& [id, v] : overrides) engine.params().set(id, v);
    engine.rebuildNow();

    struct Ev { double t; int type; int note; float v; };  // type: 0 on, 1 off, 2 pedal
    std::vector<Ev> ev = {
        {0.0, 0, 48, 0.7f}, {0.0, 0, 52, 0.6f}, {0.0, 0, 55, 0.6f}, {0.0, 0, 60, 0.75f},
        {1.2, 1, 48, 0}, {1.2, 1, 52, 0}, {1.2, 1, 55, 0}, {1.2, 1, 60, 0},
        {1.5, 2, 0, 1.0f}, {1.5, 0, 67, 0.5f}, {1.7, 1, 67, 0}, {1.8, 0, 72, 0.8f}, {2.0, 1, 72, 0},
        {2.3, 2, 0, 0.0f},
        {2.5, 2, 0, 1.0f},
    };
    for (int i = 0; i < 20; ++i) {  // fast run under the pedal (polyphony, velocity curve)
        const double t = 2.5 + 0.05 * i;
        const int note = 50 + 2 * i;
        ev.push_back({t, 0, note, 0.3f + 0.6f * static_cast<float>(i % 7) / 6.0f});
        ev.push_back({t + 0.04, 1, note, 0});
    }
    ev.push_back({3.6, 2, 0, 0.0f});
    if (engine.params().get(hk::ParamId::Instrument) == static_cast<float>(HK_INSTRUMENT_DRUMS)) {
        for (const int note : {36, 38, 42, 51, 49}) {  // the phrase is above the kit's main drums
            ev.push_back({3.7, 0, note, 0.8f});
            ev.push_back({3.8, 1, note, 0});
        }
    }

    const auto total = static_cast<size_t>(4.6 * kFs);
    Audio a;
    a.l.resize(total);
    a.r.resize(total);
    for (size_t pos = 0; pos < total; pos += hk::kBlockSize) {
        for (const Ev& e : ev) {
            const auto f = static_cast<size_t>(e.t * kFs);
            if (f >= pos && f < pos + hk::kBlockSize) {
                if (e.type == 0) engine.noteOn(e.note, e.v);
                else if (e.type == 1) engine.noteOff(e.note);
                else engine.setPedal(hk::Pedal::Sustain, e.v);
            }
        }
        engine.render(a.l.data() + pos, a.r.data() + pos, hk::kBlockSize);
    }
    return a;
}

double energy(const Audio& a, double t0, double t1) {
    double e = 0.0;
    for (size_t i = static_cast<size_t>(t0 * kFs); i < static_cast<size_t>(t1 * kFs) && i < a.l.size(); ++i) {
        e += static_cast<double>(a.l[i]) * a.l[i] + static_cast<double>(a.r[i]) * a.r[i];
    }
    return e;
}

double differenceDb(const Audio& a, const Audio& b) {
    double num = 0.0, den = 1e-30;
    for (size_t i = 0; i < a.l.size(); ++i) {
        const double dl = a.l[i] - b.l[i], dr = a.r[i] - b.r[i];
        num += dl * dl + dr * dr;
        den += static_cast<double>(a.l[i]) * a.l[i] + static_cast<double>(a.r[i]) * a.r[i];
    }
    return 10.0 * std::log10(num / den + 1e-30);
}

/** Magnitude spectrum (mono) of a segment via a direct DFT on a decimated grid of bins. */
double spectralCentroid(const Audio& a, double t0, double t1) {
    const auto start = static_cast<size_t>(t0 * kFs);
    const size_t n = 8192;
    std::vector<std::complex<double>> x(n);
    for (size_t i = 0; i < n; ++i) {
        const double w = 0.5 - 0.5 * std::cos(2.0 * M_PI * i / (n - 1));
        const size_t j = std::min(a.l.size() - 1, start + i);
        x[i] = w * 0.5 * (a.l[j] + a.r[j]);
    }
    // Radix-2 FFT (test helper only).
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const auto w = std::polar(1.0, -2.0 * M_PI / static_cast<double>(len));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> wn = 1.0;
            for (size_t k = 0; k < len / 2; ++k) {
                const auto u = x[i + k], v = x[i + k + len / 2] * wn;
                x[i + k] = u + v;
                x[i + k + len / 2] = u - v;
                wn *= w;
            }
        }
    }
    double num = 0.0, den = 1e-30;
    for (size_t k = 1; k < n / 2; ++k) {
        const double m = std::abs(x[k]);
        num += m * k * kFs / n;
        den += m;
    }
    (void)t1;
    return num / den;
}

/** Energy of the mono signal at frequency f (single-bin DFT over a segment). */
double toneEnergy(const Audio& a, double t0, double t1, double f) {
    std::complex<double> acc = 0.0;
    for (size_t i = static_cast<size_t>(t0 * kFs); i < static_cast<size_t>(t1 * kFs); ++i) {
        acc += 0.5 * (a.l[i] + a.r[i]) * std::polar(1.0, -2.0 * M_PI * f * i / kFs);
    }
    return std::norm(acc);
}

/** Context (preset + extra overrides) in which a parameter is tested. */
struct Context {
    const char* preset;
    std::vector<std::pair<hk::ParamId, float>> overrides;
};

Context contextFor(hk::ParamId id, const hk::ParamSpec& spec) {
    using P = hk::ParamId;
    if (id == P::Tempo || id == P::ArpMode || id == P::ArpRate || id == P::ArpOctaves || id == P::ArpGate || id == P::ArpHold) {
        return {"Concert Grand", {{P::ArpOn, 1.0f}}};
    }
    if (id == P::SynthLfoSync) return {"Unison Lead", {{P::SynthVibrato, 0.6f}}};
    if (id == P::FxDelaySync) return {"Tine Space Echo", {}};
    if (id == P::FxPhaserRate) return {"Tine Phase", {}};
    if (id == P::FxChorusRate) return {"Tine Chorus Ballad", {}};
    if (id == P::FxDelayTime || id == P::FxDelayFeedback) return {"Tine Space Echo", {}};
    if (id == P::RotarySpeed) return {"Gospel", {}};
    if (id == P::AmbienceBlend) return {"Concert Grand", {{P::AmbienceScene, 1.0f}, {P::AmbienceScene2, 2.0f}}};
    if (id == P::AmbienceLevel || id == P::AmbienceTone || id == P::AmbienceMotion || id == P::AmbienceDistance ||
        id == P::AmbienceWidth || id == P::AmbienceDuck || id == P::AmbienceEvolve || id == P::AmbienceDetail ||
        id == P::AmbienceDrift || id == P::AmbienceSwell || id == P::AmbienceFollow) {
        return {"Concert Grand", {{P::AmbienceScene, 1.0f}}};
    }
    if (id == P::AmbienceLowCut) return {"Concert Grand", {{P::AmbienceScene, 4.0f}}};
    if (id == P::AmbienceKey) return {"Concert Grand", {{P::AmbienceScene, 22.0f}, {P::AmbienceMotion, 1.0f}}};
    if (id == P::AmbienceSwellTime) return {"Concert Grand", {{P::AmbienceScene, 1.0f}, {P::AmbienceSwell, 0.8f}}};
    if (id == P::PartReverbSend || id == P::ReverbType) return {"Concert Hall", {}};
    if (id == P::GuitarDrive) return {"Clean Single Coil", {}};
    if (spec.instruments == hk::kMaskGuitar) return {"Spanish Cedar", {}};
    if (spec.instruments == hk::kMaskDrums) return {"Studio Kit", {}};
    if (spec.instruments == hk::kMaskModal) {
        if (id == P::ModalDamping) return {"Vibraphone", {{P::ModalDecay, 3.0f}}};
        if (id == P::ModalTremoloRate) return {"Vibraphone", {{P::ModalTremolo, 0.8f}}};
        return {"Vibraphone", {}};
    }
    if (spec.instruments == hk::kMaskParticles) return {"Frozen Bells", {{P::ParticleDensity, 40.0f}}};
    if (spec.instruments == hk::kMaskSynth) {
        if (id == P::SynthSpread) return {"Warm Pad", {{P::SynthUnison, 3.0f}}};
        if (id == P::SynthFilterAttack || id == P::SynthFilterDecay || id == P::SynthFilterSustain ||
            id == P::SynthFilterRelease || id == P::SynthFilterEnv) {
            return {"Brass Stabs", {}};
        }
        if (id == P::SynthLfoRate) return {"Analog Strings", {}};
        if (id == P::SynthPulseWidth) return {"Unison Lead", {{P::SynthWave1, 1.0f}}};
        if (id == P::SynthLfoPulse) return {"Unison Lead", {{P::SynthWave1, 1.0f}, {P::SynthLfoRate, 3.0f}}};
        if (id == P::SynthSync) return {"Unison Lead", {{P::SynthOsc2Semitones, -7.0f}}};
        if (id == P::SynthPolyEnv) return {"Brass Stabs", {}};
        if (id == P::SynthPolyDest) return {"Unison Lead", {{P::SynthPolyOsc, 0.3f}}};
        if (id == P::SynthLfoShape || id == P::SynthLfoDelay) {
            return {"Unison Lead", {{P::SynthVibrato, 0.6f}, {P::SynthLfoRate, 3.0f}}};
        }
        return {"Unison Lead", {}};
    }
    if (id == P::FxPhaserRate) return {"Tine Phase", {}};
    if (spec.instruments == hk::kMaskOrgan) {
        // Percussion parameters only matter with percussion on.
        if (id == P::PercHarmonic || id == P::PercDecay || id == P::PercVolume) return {"Jazz Percussion", {}};
        if (id == P::Drawbar1) return {"Full Organ", {}};
        return {"Gospel", {}};
    }
    if (spec.instruments == hk::kMaskElectric) {
        if (id == P::EpTremoloRate || id == P::EpTremoloStereo) return {"Tine Suitcase", {}};
        return {"Tine Stage", {}};
    }
    if (id == P::OctaveChoir) return {"Harpsichord 8'", {}};
    if (id == P::TemperamentKey) return {"Concert Grand", {{P::Temperament, 2.0f}}};
    if (id == P::MechanicalNoise) return {"Concert Grand", {{P::PedalNoise, 1.0f}}};
    if (id == P::HammerKnock) return {"Concert Grand", {{P::HammerNoise, 1.0f}}};
    return {"Concert Grand", {}};
}

/** Value of a parameter after loading `preset` (the starting point of the sweep). */
float presetValue(const char* preset, hk::ParamId id) {
    hk::ParameterStore store;
    hk::applyPreset(store, presetIndex(preset));
    return store.get(id);
}

/** The far end of the range from `current` (or the next choice). */
float alternateValue(const hk::ParamSpec& s, float current) {
    if (s.flags & (HK_PARAM_FLAG_CHOICE | HK_PARAM_FLAG_TOGGLE)) {
        const float next = current + 1.0f;
        return next > s.maxValue ? s.minValue : next;
    }
    return (current - s.minValue) > (s.maxValue - current) ? s.minValue : s.maxValue;
}

}  // namespace

TEST_CASE("parameters: every visible parameter audibly changes the sound") {
    const auto& table = hk::paramTable();
    int tested = 0;
    for (int32_t i = 0; i < hk::kParamCount; ++i) {
        const hk::ParamSpec& spec = table[static_cast<size_t>(i)];
        if (spec.flags & HK_PARAM_FLAG_HIDDEN) continue;
        const auto id = static_cast<hk::ParamId>(i);
        // These act on what another part plays. "particles: a Live cloud..." covers them.
        if (id == hk::ParamId::ParticleFreeze || id == hk::ParamId::ParticleRegion) continue;
        // Only heard with the wheel moved. "pitch bend: the wheel bends..." covers it.
        if (id == hk::ParamId::BendRange) continue;
        const Context ctx = contextFor(id, spec);
        const Audio base = renderPhrase(ctx.preset, ctx.overrides);
        auto changed = ctx.overrides;
        changed.emplace_back(id, alternateValue(spec, presetValue(ctx.preset, id)));
        const Audio alt = renderPhrase(ctx.preset, changed);
        const double d = differenceDb(base, alt);
        std::printf("    %-22s (%-16s) %7.1f dB\n", spec.id, ctx.preset, d);
        CHECK(d > kMinDifferenceDb);
        ++tested;
    }
    CHECK(tested > 60);
}

TEST_CASE("presets: a change of patch keeps the player's tempo") {
    // The band and the arpeggiators share one tempo; loading a sound mid-song must not reset it.
    hk::ParameterStore store;
    store.set(hk::ParamId::Tempo, 93.0f);
    hk::applyPreset(store, presetIndex("Tine Stage"));
    CHECK_NEAR(store.get(hk::ParamId::Tempo), 93.0f, 1e-6f);
    hk::applyPreset(store, presetIndex("Concert Grand"));
    CHECK_NEAR(store.get(hk::ParamId::Tempo), 93.0f, 1e-6f);
}

TEST_CASE("parameters: identical settings render identically (determinism)") {
    const Audio a = renderPhrase("Gospel", {});
    const Audio b = renderPhrase("Gospel", {});
    CHECK(differenceDb(a, b) < -200.0);
}

TEST_CASE("parameters: physical direction checks (acoustic)") {
    using P = hk::ParamId;
    const char* g = "Anechoic";
    auto centroid = [&](std::vector<std::pair<P, float>> o) { return spectralCentroid(renderPhrase(g, o), 0.05, 0.25); };
    CHECK(centroid({{P::HammerHardness, 0.9f}}) > centroid({{P::HammerHardness, 0.1f}}));
    CHECK(centroid({{P::SoundboardBrightness, 1.0f}}) > centroid({{P::SoundboardBrightness, -1.0f}}));
    CHECK(centroid({{P::Tone, 8.0f}}) > centroid({{P::Tone, -8.0f}}));
    CHECK(centroid({{P::Excitation, 1.0f}}) > centroid({{P::Excitation, 0.0f}}));

    // Sustain: more aftersound energy while the chord is held (0.8-1.2 s).
    CHECK(energy(renderPhrase(g, {{P::Sustain, 3.0f}}), 0.8, 1.2) > energy(renderPhrase(g, {{P::Sustain, 0.4f}}), 0.8, 1.2));
    // Dampers: less energy after the release at 1.2 s.
    CHECK(energy(renderPhrase(g, {{P::DamperStrength, 2.5f}}), 1.3, 1.5) <
          energy(renderPhrase(g, {{P::DamperStrength, 0.3f}}), 1.3, 1.5));
    // Room: more tail with more reverb.
    CHECK(energy(renderPhrase("Concert Grand", {{P::ReverbMix, 0.8f}}), 4.0, 4.6) >
          energy(renderPhrase("Concert Grand", {{P::ReverbMix, 0.0f}}), 4.0, 4.6));
    // Volume: -12 dB within half a dB.
    // (both renders well below the output limiter, so the ratio is exact)
    const double e0 = energy(renderPhrase(g, {{P::Volume, -12.0f}}), 0.0, 1.0);
    const double e1 = energy(renderPhrase(g, {{P::Volume, -24.0f}}), 0.0, 1.0);
    CHECK_NEAR(10.0 * std::log10(e1 / e0), -12.0, 0.5);
    // Tuning: A4 = 466 Hz moves the C4 fundamental up by a semitone.
    const double c4 = 261.63, c4Sharp = c4 * 466.0 / 440.0;
    const Audio sharp = renderPhrase(g, {{P::TuningA4, 466.0f}});
    CHECK(toneEnergy(sharp, 0.1, 1.0, c4Sharp) > 10.0 * toneEnergy(sharp, 0.1, 1.0, c4));
    // Width 0 collapses the image to mono.
    const Audio mono = renderPhrase(g, {{P::StereoWidth, 0.0f}});
    double side = 0.0, mid = 0.0;
    for (size_t i = 0; i < mono.l.size(); ++i) {
        side += std::pow(mono.l[i] - mono.r[i], 2.0);
        mid += std::pow(mono.l[i] + mono.r[i], 2.0);
    }
    CHECK(side < 1e-4 * mid);
}

TEST_CASE("parameters: the body controls move the sound the right way") {
    using P = hk::ParamId;
    const char* g = "Anechoic";
    auto centroid = [&](std::vector<std::pair<P, float>> o) { return spectralCentroid(renderPhrase(g, o), 0.05, 0.6); };
    CHECK(centroid({{P::BoardFullness, 1.0f}}) < centroid({{P::BoardFullness, 0.0f}}));
    CHECK(centroid({{P::BoardSize, 1.5f}}) < centroid({{P::BoardSize, 0.6f}}));
    CHECK(centroid({{P::CaseLevel, 1.0f}}) < centroid({{P::CaseLevel, 0.0f}}));

    // Power: a livelier board is louder at first and spends the strings sooner.
    const Audio strong = renderPhrase(g, {{P::BoardPower, 2.0f}});
    const Audio weak = renderPhrase(g, {{P::BoardPower, 0.5f}});
    CHECK(energy(strong, 0.0, 0.2) > 2.0 * energy(weak, 0.0, 0.2));
    CHECK(energy(strong, 0.8, 1.2) / energy(strong, 0.0, 0.2) < energy(weak, 0.8, 1.2) / energy(weak, 0.0, 0.2));

    // Fullness moves the balance, not the level.
    const double thin = energy(renderPhrase(g, {{P::BoardFullness, 0.0f}}), 0.0, 1.0);
    const double thick = energy(renderPhrase(g, {{P::BoardFullness, 1.0f}}), 0.0, 1.0);
    CHECK_NEAR(10.0 * std::log10(thick / thin), 0.0, 3.0);

    // String length: longer bass strings are less stiff, and the top of the keyboard is untouched.
    hk::DesignParams shortStrings, longStrings;
    shortStrings.stringLength = 0.6;
    longStrings.stringLength = 1.3;
    CHECK(hk::designKey(10, longStrings).inharmonicity < hk::designKey(10, shortStrings).inharmonicity);
    CHECK(hk::designKey(10, longStrings).lengthM > hk::designKey(10, shortStrings).lengthM);
    CHECK_NEAR(hk::designKey(87, longStrings).lengthM, hk::designKey(87, shortStrings).lengthM, 1e-9);
}

TEST_CASE("parameters: the body stays stable at the ends of its ranges") {
    using P = hk::ParamId;
    const std::vector<std::vector<std::pair<P, float>>> extremes = {
        {{P::BoardPower, 2.0f}, {P::StringLength, 1.3f}, {P::BoardSize, 1.5f}, {P::CaseSize, 2.0f},
         {P::CaseRing, 3.0f}, {P::CaseWood, 1.0f}, {P::CaseLevel, 1.0f}, {P::BoardFullness, 1.0f}},
        {{P::BoardPower, 0.5f}, {P::StringLength, 0.6f}, {P::BoardSize, 0.6f}, {P::CaseSize, 0.5f},
         {P::CaseRing, 0.1f}, {P::CaseWood, -1.0f}, {P::CaseLevel, 0.0f}, {P::BoardFullness, 0.0f}},
    };
    for (const auto& settings : extremes) {
        const Audio a = renderPhrase("Concert Grand", settings);
        float peak = 0.0f;
        for (size_t i = 0; i < a.l.size(); ++i) peak = std::max({peak, std::abs(a.l[i]), std::abs(a.r[i])});
        CHECK(std::isfinite(peak));
        CHECK(peak > 1e-3f);
        CHECK(peak <= 1.01f);
    }
}

TEST_CASE("parameters: physical direction checks (electric piano and organ)") {
    using P = hk::ParamId;
    auto ep = [&](std::vector<std::pair<P, float>> o) { return spectralCentroid(renderPhrase("Tine Stage", o), 0.02, 0.2); };
    CHECK(ep({{P::EpBell, 1.0f}, {P::EpHardness, 0.9f}}) > ep({{P::EpBell, 0.0f}, {P::EpHardness, 0.1f}}));
    CHECK(ep({{P::EpTreble, 10.0f}}) > ep({{P::EpTreble, -10.0f}}));
    CHECK(energy(renderPhrase("Tine Stage", {{P::EpDecay, 3.0f}}), 0.8, 1.2) >
          energy(renderPhrase("Tine Stage", {{P::EpDecay, 0.3f}}), 0.8, 1.2));

    // Organ: pulling the 4' drawbar adds energy at twice the C4 fundamental.
    const double c4 = 261.6;
    const std::vector<std::pair<P, float>> dry = {{P::RotaryMix, 0.0f}, {P::VibratoMode, 0.0f}};
    auto with = [&](float bar4) {
        auto o = dry;
        o.emplace_back(P::Drawbar4, bar4);
        return toneEnergy(renderPhrase("Flute 8'", o), 0.3, 1.1, 2.0 * c4);
    };
    CHECK(with(8.0f) > 30.0 * with(0.0f));
    // Organ tone and drive brighten.
    auto organCentroid = [&](std::vector<std::pair<P, float>> o) {
        o.insert(o.end(), dry.begin(), dry.end());
        return spectralCentroid(renderPhrase("Gospel", o), 0.3, 1.0);
    };
    CHECK(organCentroid({{P::OrganTone, 1.0f}}) > organCentroid({{P::OrganTone, 0.0f}}));
    CHECK(organCentroid({{P::OrganDrive, 1.0f}}) > organCentroid({{P::OrganDrive, 0.0f}}));
    // Percussion adds a decaying third harmonic (2 2/3' = 3x the fundamental) at the attack.
    auto perc = [&](float on) {
        auto o = dry;
        o.emplace_back(P::PercOn, on);
        return toneEnergy(renderPhrase("Flute 8'", o), 0.0, 0.15, 3.0 * c4);
    };
    CHECK(perc(1.0f) > 10.0 * perc(0.0f));
}

TEST_CASE("rotary speaker: rotors accelerate to the fast speed and brake") {
    hk::RotarySpeaker rotary;
    rotary.prepare(kFs);
    std::vector<float> in(hk::kBlockSize, 0.0f), l(hk::kBlockSize), r(hk::kBlockSize);
    hk::RotarySettings s;
    s.speed = 1;
    rotary.setSettings(s);
    for (int b = 0; b < static_cast<int>(6.0 * kFs / hk::kBlockSize); ++b) rotary.process(in.data(), l.data(), r.data(), hk::kBlockSize);
    CHECK_NEAR(rotary.hornRps(), 6.7, 0.1);
    CHECK_NEAR(rotary.drumRps(), 5.7, 0.4);
    s.speed = 2;
    rotary.setSettings(s);
    for (int b = 0; b < static_cast<int>(12.0 * kFs / hk::kBlockSize); ++b) rotary.process(in.data(), l.data(), r.data(), hk::kBlockSize);
    CHECK(rotary.hornRps() < 0.05);
    CHECK(rotary.drumRps() < 0.2);
}

TEST_CASE("string coupling: two-way coupling is stable at maximum and audible") {
    // Dense fortissimo cluster with the pedal down: every string drives every other through the
    // bridge. The level must decay monotonically (per second) and stay finite.
    hk::Engine engine(kFs, hk::kBlockSize);
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.params().set(hk::ParamId::Sympathetic, 1.0f);
    // Everything that strengthens the coupling through the bridge, at its maximum together.
    for (const auto id : {hk::ParamId::BridgeCoupling, hk::ParamId::BoardPower, hk::ParamId::Sustain}) {
        engine.params().set(id, hk::paramSpec(id).maxValue);
    }
    engine.rebuildNow();
    engine.setPedal(hk::Pedal::Sustain, 1.0f);
    for (int note : {24, 31, 36, 40, 43, 48, 52, 55, 60, 64, 67, 72, 76, 79, 84, 88, 91, 96}) engine.noteOn(note, 1.0f);
    std::vector<float> l(hk::kBlockSize), r(hk::kBlockSize);
    double previous = 1e30;
    bool finite = true, decaying = true;
    for (int second = 0; second < 10; ++second) {
        double e = 0.0;
        for (int b = 0; b < static_cast<int>(kFs) / hk::kBlockSize; ++b) {
            engine.render(l.data(), r.data(), hk::kBlockSize);
            for (int n = 0; n < hk::kBlockSize; ++n) {
                finite = finite && std::isfinite(l[n]) && std::isfinite(r[n]);
                e += static_cast<double>(l[n]) * l[n];
            }
        }
        if (second >= 2 && e > previous * 1.05) decaying = false;  // allow tiny beats
        previous = e;
    }
    CHECK(finite);
    CHECK(decaying);

    const Audio withCoupling = renderPhrase("Concert Grand", {{hk::ParamId::Sympathetic, 1.0f}});
    const Audio without = renderPhrase("Concert Grand", {{hk::ParamId::Sympathetic, 0.0f}});
    CHECK(differenceDb(withCoupling, without) > -40.0);
}

/**
 * @file Sweep.cpp
 * @brief The shared set-up of the control audits: the instruments, the phrase and one render.
 */
#include "Sweep.h"

#include <cstring>
#include <string>

#include "core/Presets.h"

namespace hk::audit {

const std::array<InstrumentContext, 8> kInstruments = {{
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


/** Plays the phrase: a chord, a release, the pedal, staccato notes and a fast run. */
void playPhrase(hk::Engine& engine, Audio& out, double seconds) {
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

    const auto blocks = static_cast<size_t>(seconds * kFs / hk::kBlockSize);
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

void playHeld(hk::Engine& engine, Audio& out, double seconds) {
    bool drums = false;
    for (int32_t part = 0; part < hk::kNumKeyboardParts; ++part) {
        drums = drums || engine.partStatus(part).instrument == HK_INSTRUMENT_DRUMS;
    }
    // A kit holds nothing: it gets each piece struck on its own instead (kick, snare, side stick,
    // closed and open hat, low tom, ride, crash), so a control of one of them is not buried under
    // the others as it is in the phrase.
    struct Hit { double t; int note; bool on; };
    std::vector<Hit> hits;
    if (drums) {
        const int pieces[] = {36, 38, 37, 42, 46, 45, 51, 49};
        double t = 0.0;
        for (const int note : pieces) {
            hits.push_back({t, note, true});
            hits.push_back({t + 0.1, note, false});
            t += 0.33;
        }
    } else {
        for (const int note : {48, 55, 64, 67}) {
            hits.push_back({0.0, note, true});
            hits.push_back({seconds - 0.5, note, false});
        }
    }
    const auto blocks = static_cast<size_t>(seconds * kFs / hk::kBlockSize);
    std::vector<float> l(hk::kBlockSize), r(hk::kBlockSize);
    out.samples.clear();
    out.samples.reserve(blocks * hk::kBlockSize * 2);
    for (size_t b = 0; b < blocks; ++b) {
        const double from = static_cast<double>(b) * hk::kBlockSize / kFs;
        const double to = from + hk::kBlockSize / kFs;
        for (const Hit& hit : hits) {
            if (hit.t < from || hit.t >= to) continue;
            if (hit.on) engine.noteOn(hit.note, 0.8f);
            else engine.noteOff(hit.note);
        }
        engine.render(l.data(), r.data(), hk::kBlockSize);
        out.samples.insert(out.samples.end(), l.begin(), l.end());
        out.samples.insert(out.samples.end(), r.begin(), r.end());
    }
}

/** Renders one setting. Returns false if a value did not read back. */
bool render(const InstrumentContext& instrument, int32_t part, const Overrides& overrides, ParamId id, float* value,
            Audio& out, float* heard, double seconds, Stimulus stimulus) {
    return renderPreset(hk::findPreset(instrument.preset), part, overrides, id, value, out, heard, seconds, stimulus);
}

bool renderPreset(int32_t preset, int32_t part, const Overrides& overrides, ParamId id, float* value, Audio& out,
                  float* heard, double seconds, Stimulus stimulus) {
    hk::Engine engine(kFs, hk::kBlockSize);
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
    if (stimulus == Stimulus::Held) playHeld(engine, out, seconds);
    else playPhrase(engine, out, seconds);
    return true;
}

}  // namespace hk::audit

/**
 * @file TestEngine.cpp
 * @brief End-to-end engine tests: the public C API, keyboard parts and seamless changes.
 */
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "TestFramework.h"
#include "core/Engine.h"
#include "core/Presets.h"
#include "hk_engine.h"

namespace {
/** Renders `seconds` and returns the peak absolute sample; fails on non-finite output. */
float renderPeak(hk_engine* e, double seconds, int block = 512) {
    std::vector<float> l(static_cast<size_t>(block)), r(static_cast<size_t>(block));
    float peak = 0.0f;
    const int blocks = static_cast<int>(seconds * 48000.0 / block);
    for (int b = 0; b < blocks; ++b) {
        hk_engine_render(e, l.data(), r.data(), block);
        for (int n = 0; n < block; ++n) {
            if (!std::isfinite(l[n]) || !std::isfinite(r[n])) return -1.0f;
            peak = std::max({peak, std::abs(l[n]), std::abs(r[n])});
        }
    }
    return peak;
}
}  // namespace

TEST_CASE("engine: silence in, silence out") {
    hk_engine* e = hk_engine_create(48000.0, 512);
    CHECK(e != nullptr);
    CHECK(renderPeak(e, 0.5) == 0.0f);
    hk_engine_destroy(e);
}

TEST_CASE("engine: a note sounds, stays bounded and is damped after release") {
    hk_engine* e = hk_engine_create(48000.0, 512);
    hk_engine_set_param(e, hk_param_find("reverb_mix"), 0.0f);
    hk_engine_note_on(e, 60, 0.8f);
    const float attack = renderPeak(e, 0.5);
    CHECK(attack > 1e-3f);
    CHECK(attack <= 1.0f);
    hk_status st{};
    hk_engine_get_status(e, &st);
    CHECK(st.active_voices == 1);
    hk_engine_note_off(e, 60);
    renderPeak(e, 1.0);
    const float after = renderPeak(e, 0.2);
    CHECK(after < attack * 0.01f);  // damper: > 40 dB down 1 s after release
    hk_engine_destroy(e);
}

TEST_CASE("engine: sustain pedal keeps the note ringing") {
    hk_engine* e = hk_engine_create(48000.0, 256);
    hk_engine_set_param(e, hk_param_find("reverb_mix"), 0.0f);
    hk_engine_set_pedal(e, HK_PEDAL_SUSTAIN, 1.0f);
    hk_engine_note_on(e, 48, 0.7f);
    const float attack = renderPeak(e, 0.3, 256);
    hk_engine_note_off(e, 48);
    renderPeak(e, 1.0, 256);
    const float later = renderPeak(e, 0.2, 256);
    CHECK(later > attack * 0.05f);
    hk_engine_destroy(e);
}

TEST_CASE("engine: raw MIDI, odd buffer sizes, all-notes-off") {
    hk_engine* e = hk_engine_create(44100.0, 1024);
    const uint8_t msgs[] = {0x90, 64, 100, 67, 90, 0xB0, 64, 127, 0x80, 64, 0};
    hk_engine_send_midi(e, msgs, sizeof(msgs));
    std::vector<float> l(333), r(333);
    for (int i = 0; i < 20; ++i) hk_engine_render(e, l.data(), r.data(), 333);
    hk_status st{};
    hk_engine_get_status(e, &st);
    CHECK(st.active_voices == 2);
    CHECK(st.sustain_pedal > 0.5f);
    float levels[HK_NUM_KEYS];
    uint8_t held[HK_NUM_KEYS];
    CHECK(hk_engine_get_key_states(e, levels, held, HK_NUM_KEYS) == HK_NUM_KEYS);
    CHECK(held[67 - HK_FIRST_KEY] == 1);
    CHECK(levels[64 - HK_FIRST_KEY] > 0.0f);
    float scope[1024];
    CHECK(hk_engine_read_scope(e, scope, 1024) == 1024);

    hk_engine_all_notes_off(e);
    for (int i = 0; i < 20; ++i) hk_engine_render(e, l.data(), r.data(), 333);
    hk_engine_get_status(e, &st);
    CHECK(st.active_voices == 0);
    hk_engine_destroy(e);
}

TEST_CASE("engine: parameter table and presets") {
    CHECK(hk_param_count() > 20);
    hk_param_info info{};
    for (int i = 0; i < hk_param_count(); ++i) {
        CHECK(hk_param_get_info(i, &info));
        CHECK(info.min_value <= info.default_value && info.default_value <= info.max_value);
        CHECK(hk_param_find(info.id) == i);
    }
    hk_engine* e = hk_engine_create(48000.0, 512);
    const int hardness = hk_param_find("hammer_hardness");
    hk_engine_set_param(e, hardness, 5.0f);
    CHECK(hk_engine_get_param(e, hardness) == 1.0f);  // clamped
    for (int p = 0; p < hk_preset_count(); ++p) CHECK(hk_engine_apply_preset(e, p));
    hk_engine_destroy(e);
}

TEST_CASE("engine: structural parameter change rebuilds the model asynchronously") {
    hk_engine* e = hk_engine_create(48000.0, 512);
    hk_status st{};
    hk_engine_get_status(e, &st);
    const uint32_t gen = st.model_generation;
    hk_engine_set_param(e, hk_param_find("inharmonicity"), 1.7f);
    std::vector<float> l(512), r(512);
    for (int i = 0; i < 400 && st.model_generation == gen; ++i) {  // up to ~4 s of audio
        hk_engine_render(e, l.data(), r.data(), 512);
        struct timespec ts{0, 10'000'000};
        nanosleep(&ts, nullptr);
        hk_engine_get_status(e, &st);
    }
    CHECK(st.model_generation != gen);
    hk_engine_destroy(e);
}

// ---- Parts ----------------------------------------------------------------------------------

namespace {

constexpr double kPartFs = 48000.0;

int factoryPreset(const char* name) {
    const auto presets = hk::factoryPresets();
    for (size_t i = 0; i < presets.size(); ++i) {
        if (std::string(presets[i].name) == name) return static_cast<int>(i);
    }
    return -1;
}

/** Renders `seconds` of audio, appending to `out`. */
void renderSeconds(hk::Engine& engine, double seconds, std::vector<float>& out) {
    const auto blocks = static_cast<size_t>(seconds * kPartFs / hk::kBlockSize);
    std::vector<float> l(hk::kBlockSize), r(hk::kBlockSize);
    for (size_t b = 0; b < blocks; ++b) {
        engine.render(l.data(), r.data(), hk::kBlockSize);
        for (size_t n = 0; n < l.size(); ++n) out.push_back(l[n] + r[n]);
    }
}

double rmsOf(const std::vector<float>& x, size_t from = 0) {
    double sum = 0.0;
    for (size_t i = from; i < x.size(); ++i) sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / static_cast<double>(std::max<size_t>(1, x.size() - from)));
}

double differenceRms(const std::vector<float>& a, const std::vector<float>& b) {
    double sum = 0.0;
    const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) sum += std::pow(static_cast<double>(a[i]) - b[i], 2.0);
    return std::sqrt(sum / static_cast<double>(std::max<size_t>(1, n)));
}

/** Plays a chord in `engine` and renders it. */
std::vector<float> playChord(hk::Engine& engine, double seconds = 1.0) {
    std::vector<float> out;
    for (int note : {48, 60, 64, 67}) engine.noteOn(note, 0.7f);
    renderSeconds(engine, seconds, out);
    return out;
}

hk::PartSettings enabledPart(hk::Engine& engine, int32_t part) {
    hk::PartSettings s = engine.partSettings(part);
    s.enabled = true;
    return s;
}

}  // namespace

TEST_CASE("parts: a built but disabled part leaves Main sample-identical") {
    hk::Engine plain(kPartFs, hk::kBlockSize);
    plain.applyPreset(factoryPreset("Tine Stage"));
    const std::vector<float> a = playChord(plain);

    hk::Engine built(kPartFs, hk::kBlockSize);
    built.applyPreset(factoryPreset("Tine Stage"));
    built.applyPartPreset(HK_PART_COUPLED, factoryPreset("Gospel"));  // built, never enabled
    const std::vector<float> b = playChord(built);

    CHECK(a.size() == b.size());
    CHECK(differenceRms(a, b) == 0.0);
}

TEST_CASE("parts: Coupled stacks on Main and sounds with it") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    const double alone = rmsOf(playChord(engine), 4800);
    engine.allNotesOff();

    hk::Engine stacked(kPartFs, hk::kBlockSize);
    stacked.applyPreset(factoryPreset("Tine Stage"));
    stacked.applyPartPreset(HK_PART_COUPLED, factoryPreset("Gospel"));
    stacked.setPart(HK_PART_COUPLED, enabledPart(stacked, HK_PART_COUPLED));
    CHECK(rmsOf(playChord(stacked), 4800) > 1.3 * alone);
    CHECK(stacked.partStatus(HK_PART_COUPLED).instrument == HK_INSTRUMENT_ORGAN);
    CHECK(stacked.status().activeVoices > 4);
}

TEST_CASE("parts: key ranges split the keyboard") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    engine.applyPartPreset(HK_PART_LOWER, factoryPreset("Gospel"));
    hk::PartSettings main = engine.partSettings(HK_PART_MAIN);
    main.keyLow = 60;
    engine.setPart(HK_PART_MAIN, main);
    engine.setPart(HK_PART_LOWER, enabledPart(engine, HK_PART_LOWER));  // default: up to B3

    std::vector<float> out;
    engine.noteOn(72, 0.7f);
    renderSeconds(engine, 0.1, out);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 1);
    CHECK(engine.partStatus(HK_PART_LOWER).activeVoices == 0);

    engine.noteOn(40, 0.7f);
    renderSeconds(engine, 0.1, out);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 1);
    CHECK(engine.partStatus(HK_PART_LOWER).activeVoices >= 1);
}

TEST_CASE("parts: velocity ranges select who plays") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPartPreset(HK_PART_COUPLED, factoryPreset("Tine Stage"));
    hk::PartSettings coupled = enabledPart(engine, HK_PART_COUPLED);
    coupled.velocityLow = 100;
    engine.setPart(HK_PART_COUPLED, coupled);

    std::vector<float> out;
    engine.noteOn(60, 0.3f);
    renderSeconds(engine, 0.05, out);
    CHECK(engine.partStatus(HK_PART_COUPLED).activeVoices == 0);
    engine.noteOn(64, 0.95f);
    renderSeconds(engine, 0.05, out);
    CHECK(engine.partStatus(HK_PART_COUPLED).activeVoices == 1);
}

TEST_CASE("parts: transpose moves pitch and releases the right key") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    hk::PartSettings main = engine.partSettings(HK_PART_MAIN);
    main.transpose = 12;
    engine.setPart(HK_PART_MAIN, main);

    std::vector<float> out, levels(hk::kNumKeys);
    engine.noteOn(60, 0.8f);
    renderSeconds(engine, 0.1, out);
    engine.keyStates(levels.data(), nullptr, hk::kNumKeys);
    CHECK(levels[60 + 12 - 21] > 0.0f);  // the octave above is what sounds

    main.transpose = 0;  // changed while the key is down
    engine.setPart(HK_PART_MAIN, main);
    engine.noteOff(60);
    out.clear();
    renderSeconds(engine, 3.0, out);
    CHECK(engine.status().activeVoices == 0);  // released the key it started
}

TEST_CASE("parts: Pedal plays the lowest held note and falls back on release") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPartPreset(HK_PART_PEDAL, factoryPreset("Tine Stage"));
    engine.setPart(HK_PART_PEDAL, enabledPart(engine, HK_PART_PEDAL));

    std::vector<float> out, levels(hk::kNumKeys);
    const auto level = [&](int midi) {
        engine.keyStates(levels.data(), nullptr, hk::kNumKeys);
        return levels[static_cast<size_t>(midi - 21)];
    };
    engine.noteOn(40, 0.7f);
    renderSeconds(engine, 0.05, out);
    CHECK(engine.partStatus(HK_PART_PEDAL).activeVoices == 1);
    engine.noteOn(36, 0.7f);  // lower: takes over
    renderSeconds(engine, 0.05, out);
    CHECK(level(36) > 0.0f);
    engine.noteOff(36);  // back to the one still held
    renderSeconds(engine, 0.05, out);
    CHECK(level(40) > 0.0f);
    engine.noteOff(40);
    out.clear();
    renderSeconds(engine, 3.0, out);
    CHECK(engine.partStatus(HK_PART_PEDAL).activeVoices == 0);
}

TEST_CASE("parts: Morph crossfades Main and Coupled, and ignores Lower") {
    const auto render = [](float morph) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.applyPreset(factoryPreset("Tine Stage"));
        engine.params().set(hk::ParamId::ReverbMix, 0.0f);
        engine.applyPartPreset(HK_PART_COUPLED, factoryPreset("Gospel"));
        engine.setPart(HK_PART_COUPLED, enabledPart(engine, HK_PART_COUPLED));
        engine.setMorph(morph);
        std::vector<float> out = playChord(engine);
        return out;
    };
    hk::Engine mainOnly(kPartFs, hk::kBlockSize);
    mainOnly.applyPreset(factoryPreset("Tine Stage"));
    mainOnly.params().set(hk::ParamId::ReverbMix, 0.0f);
    const std::vector<float> reference = playChord(mainOnly);

    // Fully at Main the organ is gone (after the first block's ramp).
    const std::vector<float> atMain = render(0.0f);
    CHECK(differenceRms(atMain, reference) < 0.02 * rmsOf(reference));
    const std::vector<float> both = render(0.5f);
    CHECK(differenceRms(both, reference) > 0.3 * rmsOf(reference));
}

TEST_CASE("parts: MIDI CC 16 drives Morph") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    const uint8_t message[3] = {0xB0, 16, 127};
    engine.sendMidi(message, 3);
    CHECK_NEAR(engine.morph(), 1.0, 1e-3);
}

TEST_CASE("parts: applying a whole preset clears the other parts") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPartPreset(HK_PART_COUPLED, factoryPreset("Gospel"));
    engine.setPart(HK_PART_COUPLED, enabledPart(engine, HK_PART_COUPLED));
    engine.setMorph(0.9f);
    engine.applyPreset(factoryPreset("Concert Grand"));
    CHECK(!engine.partSettings(HK_PART_COUPLED).enabled);
    CHECK_NEAR(engine.morph(), 0.5, 1e-6);
}

TEST_CASE("parts: disabling a part stops its notes without stopping others") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    engine.applyPartPreset(HK_PART_COUPLED, factoryPreset("Tine Stage"));
    engine.setPart(HK_PART_COUPLED, enabledPart(engine, HK_PART_COUPLED));
    std::vector<float> out;
    engine.noteOn(60, 0.7f);
    renderSeconds(engine, 0.1, out);
    hk::PartSettings off = engine.partSettings(HK_PART_COUPLED);
    off.enabled = false;
    engine.setPart(HK_PART_COUPLED, off);
    renderSeconds(engine, 3.0, out);
    CHECK(engine.partStatus(HK_PART_COUPLED).activeVoices == 0);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 1);
}

TEST_CASE("seamless: effects rack works on an acoustic part") {
    const auto render = [](float echo) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.applyPreset(factoryPreset("Anechoic"));
        engine.params().set(hk::ParamId::FxDelay, echo);
        engine.params().set(hk::ParamId::FxDelayTime, 200.0f);
        engine.rebuildNow();
        return playChord(engine, 0.6);
    };
    const std::vector<float> dry = render(0.0f), wet = render(0.8f);
    CHECK(differenceRms(dry, wet) > 0.1 * rmsOf(dry));
}

TEST_CASE("seamless: an instrument change lets the echo ring out with its old settings") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Space Echo"));
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    std::vector<float> out;
    for (int note : {60, 64, 67}) engine.noteOn(note, 0.9f);
    renderSeconds(engine, 0.2, out);
    for (int note : {60, 64, 67}) engine.noteOff(note);

    engine.applyPreset(factoryPreset("Concert Grand"));  // no echo, different instrument
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    out.clear();
    renderSeconds(engine, 1.0, out);
    CHECK(rmsOf(out, static_cast<size_t>(0.3 * kPartFs)) > 1e-4);  // repeats are still there
    CHECK(engine.params().get(hk::ParamId::Instrument) == static_cast<float>(HK_INSTRUMENT_ACOUSTIC));
}

TEST_CASE("seamless: switching back and forth never cuts a tail") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    std::vector<float> out;
    engine.noteOn(60, 0.9f);
    renderSeconds(engine, 0.2, out);
    engine.noteOff(60);
    for (const char* name : {"Gospel", "Concert Grand", "Tine Stage"}) {
        engine.applyPartPreset(HK_PART_MAIN, factoryPreset(name));
        engine.params().set(hk::ParamId::ReverbMix, 0.0f);
        renderSeconds(engine, 0.01, out);
    }
    // No sample jumps by more than the signal could: a cut tail would show as a step.
    float worst = 0.0f;
    for (size_t i = 1; i < out.size(); ++i) worst = std::max(worst, std::abs(out[i] - out[i - 1]));
    CHECK(worst < 0.5f);
}

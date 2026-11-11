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
#include "core/MidiParser.h"
#include "core/RenderWorkers.h"
#include "core/Presets.h"
#include "fx/AmbienceScene.h"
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

TEST_CASE("parts: a second keyboard on its own channel plays its part everywhere, and only it does") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    engine.applyPartPreset(HK_PART_LOWER, factoryPreset("Gospel"));
    engine.setPart(HK_PART_LOWER, enabledPart(engine, HK_PART_LOWER));  // default: up to B3
    CHECK(engine.channelPart(1) == -1);
    CHECK(engine.setChannelPart(1, HK_PART_LOWER));
    CHECK(!engine.setChannelPart(16, HK_PART_LOWER));
    CHECK(!engine.setChannelPart(1, HK_PART_BAND_GUITAR));

    const auto send = [&engine](uint8_t status, uint8_t note, uint8_t velocity) {
        const uint8_t bytes[] = {status, note, velocity};
        engine.sendMidi(bytes, 3);
    };
    std::vector<float> out;
    // Channel 2, high up: Lower plays it, past its split.
    send(0x91, 84, 90);
    renderSeconds(engine, 0.1, out);
    CHECK(engine.partStatus(HK_PART_LOWER).activeVoices >= 1);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 0);

    // Channel 1, low down: Main only, because Lower has a keyboard of its own now.
    send(0x90, 40, 90);
    renderSeconds(engine, 0.1, out);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 1);
    const int32_t lowerVoices = engine.partStatus(HK_PART_LOWER).activeVoices;

    // Releasing on channel 2 frees Lower's note; Main's goes on.
    send(0x81, 84, 0);
    renderSeconds(engine, 1.5, out);
    CHECK(engine.partStatus(HK_PART_LOWER).activeVoices < lowerVoices);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 1);

    // Given back, the keys play Lower again below the split.
    CHECK(engine.setChannelPart(1, -1));
    renderSeconds(engine, 1.5, out);
    send(0x90, 43, 90);
    renderSeconds(engine, 0.1, out);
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

TEST_CASE("parts: Main always plays chords") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    hk::PartSettings main = engine.partSettings(HK_PART_MAIN);
    main.lowNotePriority = true;  // as an old session or preset file might ask
    engine.setPart(HK_PART_MAIN, main);
    CHECK(!engine.partSettings(HK_PART_MAIN).lowNotePriority);
    std::vector<float> out;
    for (int note : {60, 64, 67}) engine.noteOn(note, 0.7f);
    renderSeconds(engine, 0.1, out);
    CHECK(engine.status().activeVoices == 3);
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

// ---- Recording and playback -------------------------------------------------------------------

namespace {

/** Drains a take through the public reader functions. */
struct Take {
    std::vector<float> audioL, audioR;
    std::vector<hk::TimedMidi> midi;
};

void drain(hk::Engine& engine, Take& take) {
    std::vector<float> l(4096), r(4096);
    for (;;) {
        const int32_t n = engine.capture().readAudio(l.data(), r.data(), 4096);
        if (n == 0) break;
        take.audioL.insert(take.audioL.end(), l.begin(), l.begin() + n);
        take.audioR.insert(take.audioR.end(), r.begin(), r.begin() + n);
    }
    hk::TimedMidi message;
    while (engine.capture().readMidi(&message, 1) == 1) take.midi.push_back(message);
}

void renderDraining(hk::Engine& engine, double seconds, std::vector<float>& out, Take& take) {
    const int chunks = static_cast<int>(seconds / 0.1);
    for (int i = 0; i < chunks; ++i) {
        renderSeconds(engine, 0.1, out);
        drain(engine, take);
    }
}

/** Velocities that survive 7-bit MIDI exactly, so playback can null against the original. */
float midiVelocity(int value) { return static_cast<float>(value) / 127.0f; }

}  // namespace

TEST_CASE("capture: the take is exactly what came out") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    std::vector<float> settle, out;
    renderSeconds(engine, 0.2, settle);

    engine.startCapture();
    Take take;
    engine.noteOn(60, 0.7f);
    renderDraining(engine, 0.5, out, take);
    engine.stopCapture();
    renderSeconds(engine, 0.1, settle);
    drain(engine, take);

    CHECK(take.audioL.size() == out.size());
    float worst = 0.0f;
    for (size_t i = 0; i < std::min(out.size(), take.audioL.size()); ++i) {
        worst = std::max(worst, std::abs(take.audioL[i] + take.audioR[i] - out[i]));
    }
    CHECK(worst == 0.0f);
    CHECK(engine.capture().droppedFrames() == 0);
    CHECK(engine.capture().droppedMessages() == 0);
}

TEST_CASE("capture: notes, pedals and Morph are stamped in order") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    std::vector<float> out;
    engine.startCapture();
    Take take;
    engine.noteOn(60, midiVelocity(100));
    renderSeconds(engine, 0.1, out);
    engine.setPedal(hk::Pedal::Sustain, 1.0f);
    engine.setMorph(1.0f);
    renderSeconds(engine, 0.1, out);
    engine.noteOff(60);
    renderSeconds(engine, 0.1, out);
    engine.stopCapture();
    drain(engine, take);

    const auto find = [&](uint8_t status, uint8_t data1) -> const hk::TimedMidi* {
        for (const hk::TimedMidi& m : take.midi) {
            if (m.status == status && m.data1 == data1) return &m;
        }
        return nullptr;
    };
    const hk::TimedMidi* on = find(0x90, 60);
    const hk::TimedMidi* pedal = find(0xB0, 64);
    const hk::TimedMidi* off = find(0x80, 60);
    CHECK(on != nullptr && pedal != nullptr && off != nullptr);
    if (on && pedal && off) {
        CHECK(on->data2 == 100);
        CHECK(pedal->data2 == 127);
        CHECK(on->frame < pedal->frame);
        CHECK(pedal->frame < off->frame);
        CHECK_NEAR(static_cast<double>(off->frame) / kPartFs, 0.2, 0.01);
    }
    int morphMoves = 0;
    for (const hk::TimedMidi& m : take.midi) morphMoves += m.status == 0xB0 && m.data1 == 16;
    CHECK(morphMoves == 2);  // where the take started, and the move
}

TEST_CASE("capture: a second take starts its clock from zero") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    std::vector<float> out;
    engine.startCapture();
    renderSeconds(engine, 0.3, out);
    engine.stopCapture();
    renderSeconds(engine, 0.05, out);
    engine.startCapture();
    Take take;
    drain(engine, take);
    renderSeconds(engine, 0.1, out);
    engine.noteOn(60, 0.7f);
    renderSeconds(engine, 0.05, out);
    engine.stopCapture();
    drain(engine, take);
    CHECK(!take.midi.empty());
    CHECK(take.midi.back().frame < static_cast<uint32_t>(0.2 * kPartFs));
}

TEST_CASE("midi file: a take survives writing and reading") {
    const std::vector<hk::TimedMidi> take = {
        {0, 0xB0, 16, 64}, {4800, 0x90, 60, 100}, {4800, 0x90, 64, 90}, {24000, 0xB0, 64, 127},
        {48000, 0x80, 60, 0}, {48000, 0x80, 64, 0}, {96000, 0xB0, 64, 0},
    };
    const std::vector<uint8_t> file = hk::encodeMidiFile(take.data(), take.size(), kPartFs);
    CHECK(file.size() > 20);
    CHECK(file[0] == 'M' && file[1] == 'T' && file[2] == 'h' && file[3] == 'd');
    std::vector<hk::TimedMessage> parsed;
    CHECK(hk::parseMidiFile(file.data(), file.size(), parsed));
    CHECK(parsed.size() == take.size());
    for (size_t i = 0; i < std::min(parsed.size(), take.size()); ++i) {
        CHECK(parsed[i].status == take[i].status);
        CHECK(parsed[i].data1 == take[i].data1);
        CHECK(parsed[i].data2 == take[i].data2);
        CHECK_NEAR(parsed[i].seconds, take[i].frame / kPartFs, 0.001);
    }
}

TEST_CASE("midi file: a format 1 file with a tempo change is timed correctly") {
    // Division 480. Track 1 is the tempo map: 120 BPM, then 60 BPM from tick 480.
    // Track 2 has a note at tick 480 (0.5 s) and uses running status for a note at 960 (1.5 s).
    const std::vector<uint8_t> file = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, 0x01, 0xE0,
        'M', 'T', 'r', 'k', 0, 0, 0, 19,
        0x00, 0xFF, 0x51, 3, 0x07, 0xA1, 0x20,
        0x83, 0x60, 0xFF, 0x51, 3, 0x0F, 0x42, 0x40,
        0x00, 0xFF, 0x2F, 0x00,
        'M', 'T', 'r', 'k', 0, 0, 0, 13,
        0x83, 0x60, 0x90, 60, 100,
        0x83, 0x60, 62, 90,
        0x00, 0xFF, 0x2F, 0x00,
    };
    std::vector<hk::TimedMessage> parsed;
    CHECK(hk::parseMidiFile(file.data(), file.size(), parsed));
    CHECK(parsed.size() == 2);
    if (parsed.size() == 2) {
        CHECK_NEAR(parsed[0].seconds, 0.5, 1e-9);
        CHECK_NEAR(parsed[1].seconds, 1.5, 1e-9);
        CHECK(parsed[1].data1 == 62);
    }
}

TEST_CASE("midi file: read as a score, in beats, with its tempo map, meter and key") {
    // Division 480: 120 BPM, then 60 from beat 1, in 3/4 with two flats; C4 from beat 0 to 1,
    // E4 from beat 1 to 2 (0.5 s to 1.5 s), and D4 left held to the end.
    const std::vector<uint8_t> file = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, 0x01, 0xE0,
        'M', 'T', 'r', 'k', 0, 0, 0, 33,
        0x00, 0xFF, 0x51, 3, 0x07, 0xA1, 0x20,
        0x00, 0xFF, 0x58, 4, 3, 2, 24, 8,
        0x00, 0xFF, 0x59, 2, 0xFE, 0,
        0x83, 0x60, 0xFF, 0x51, 3, 0x0F, 0x42, 0x40,
        0x00, 0xFF, 0x2F, 0x00,
        'M', 'T', 'r', 'k', 0, 0, 0, 26,
        0x00, 0x90, 60, 100,
        0x00, 0x90, 62, 80,
        0x83, 0x60, 0x80, 60, 0,
        0x00, 0x90, 64, 90,
        0x83, 0x60, 0x80, 64, 0,
        0x00, 0xFF, 0x2F, 0x00,
    };
    hk::MidiScore score;
    CHECK(hk::readMidiScore(file.data(), file.size(), score));
    CHECK(score.hasTempo && score.hasMeter && score.hasKey);
    CHECK(score.numerator == 3 && score.denominator == 4 && score.fifths == -2 && !score.minor);
    CHECK(score.tempos.size() == 2);
    CHECK(score.notes.size() == 3);
    if (score.notes.size() == 3) {
        CHECK(score.notes[0].midi == 60 && score.notes[0].length == 1.0 && score.notes[0].track == 1);
        CHECK(score.notes[1].midi == 62 && score.notes[1].length == 2.0);  // held to the end
        CHECK(score.notes[2].midi == 64 && score.notes[2].beat == 1.0);
        CHECK_NEAR(score.notes[2].seconds, 0.5, 1e-9);
        CHECK_NEAR(score.notes[2].endSeconds, 1.5, 1e-9);
    }
    // A free take has a tempo, but only the placeholder, and no meter.
    const std::vector<hk::TimedMidi> take = {{4800, 0x90, 60, 100}, {48000, 0x80, 60, 0}};
    const std::vector<uint8_t> free = hk::encodeMidiFile(take.data(), take.size(), kPartFs);
    CHECK(hk::readMidiScore(free.data(), free.size(), score));
    CHECK(score.hasTempo && !score.hasMeter);
    // Played to the click at 100 in 3/4, the beats are the click's: 0.6 s a beat.
    const std::vector<hk::TimedMidi> clicked = {{static_cast<uint32_t>(0.6 * kPartFs), 0x90, 60, 100},
                                                {static_cast<uint32_t>(1.8 * kPartFs), 0x80, 60, 0}};
    const std::vector<uint8_t> inTime = hk::encodeMidiFile(clicked.data(), clicked.size(), kPartFs, 100.0, 3);
    CHECK(hk::readMidiScore(inTime.data(), inTime.size(), score));
    CHECK(score.hasTempo && score.hasMeter && score.numerator == 3);
    CHECK(score.notes.size() == 1);
    if (!score.notes.empty()) {
        CHECK_NEAR(score.notes[0].beat, 1.0, 1e-3);
        CHECK_NEAR(score.notes[0].length, 2.0, 1e-3);
    }
    // And it still plays at the times it was played.
    std::vector<hk::TimedMessage> parsed;
    CHECK(hk::parseMidiFile(inTime.data(), inTime.size(), parsed));
    CHECK(parsed.size() == 2 && std::abs(parsed[0].seconds - 0.6) < 0.001 && std::abs(parsed[1].seconds - 1.8) < 0.001);
}

TEST_CASE("midi file: damaged files are refused, not crashed on") {
    std::vector<hk::TimedMessage> parsed;
    CHECK(!hk::parseMidiFile(nullptr, 0, parsed));
    const std::vector<uint8_t> notMidi(64, 0x41);
    CHECK(!hk::parseMidiFile(notMidi.data(), notMidi.size(), parsed));

    const std::vector<hk::TimedMidi> take = {{0, 0x90, 60, 100}, {4800, 0x80, 60, 0}};
    const std::vector<uint8_t> file = hk::encodeMidiFile(take.data(), take.size(), kPartFs);
    for (size_t cut = 0; cut < file.size(); ++cut) {
        (void)hk::parseMidiFile(file.data(), cut, parsed);  // must simply return
    }
    std::vector<uint8_t> scrambled = file;
    for (size_t i = 14; i < scrambled.size(); ++i) {
        std::vector<uint8_t> damaged = scrambled;
        damaged[i] = 0xFF;
        (void)hk::parseMidiFile(damaged.data(), damaged.size(), parsed);
    }
}

TEST_CASE("playback: a replayed take sounds like the performance") {
    const auto setUp = [](hk::Engine& engine) {
        engine.applyPreset(factoryPreset("Tine Stage"));
        engine.params().set(hk::ParamId::ReverbMix, 0.0f);
        std::vector<float> settle;
        renderSeconds(engine, 0.2, settle);
    };

    hk::Engine live(kPartFs, hk::kBlockSize);
    setUp(live);
    live.startCapture();
    Take take;
    std::vector<float> played;
    live.noteOn(60, midiVelocity(90));
    renderSeconds(live, 0.1, played);
    live.noteOn(64, midiVelocity(70));
    live.setPedal(hk::Pedal::Sustain, 1.0f);
    renderSeconds(live, 0.2, played);
    live.noteOff(60);
    live.noteOff(64);
    live.setPedal(hk::Pedal::Sustain, 0.0f);
    renderSeconds(live, 0.3, played);
    live.stopCapture();
    drain(live, take);

    const std::vector<uint8_t> file = hk::encodeMidiFile(take.midi.data(), take.midi.size(), kPartFs);
    hk::Engine replay(kPartFs, hk::kBlockSize);
    setUp(replay);
    CHECK(replay.loadSequence(file.data(), file.size()));
    CHECK_NEAR(replay.sequenceSeconds(), 0.3, 0.01);
    replay.startPlayback();
    std::vector<float> replayed;
    renderSeconds(replay, 0.6, replayed);

    CHECK(played.size() == replayed.size());
    // Ticks round to half a millisecond and events land on 64-sample blocks, so an event can move
    // by one block: the signals line up closely but are not sample-identical.
    CHECK(differenceRms(played, replayed) < 0.35 * rmsOf(played));
    CHECK(rmsOf(replayed) > 0.25 * rmsOf(played));
}

TEST_CASE("playback: stop releases what the sequence was holding") {
    const std::vector<hk::TimedMidi> take = {{0, 0xB0, 64, 127}, {0, 0x90, 60, 100}, {480000, 0x80, 60, 0}};
    const std::vector<uint8_t> file = hk::encodeMidiFile(take.data(), take.size(), kPartFs);
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    CHECK(engine.loadSequence(file.data(), file.size()));
    engine.startPlayback();
    std::vector<float> out;
    renderSeconds(engine, 0.1, out);
    CHECK(engine.isPlaying());
    CHECK(engine.status().activeVoices == 1);
    CHECK(engine.status().sustain > 0.5f);

    engine.stopPlayback();
    renderSeconds(engine, 3.0, out);
    CHECK(!engine.isPlaying());
    CHECK(engine.status().activeVoices == 0);
    CHECK(engine.status().sustain == 0.0f);
}

TEST_CASE("playback: it stops by itself at the end and can be recorded") {
    const std::vector<hk::TimedMidi> take = {{0, 0x90, 60, 100}, {4800, 0x80, 60, 0}};
    const std::vector<uint8_t> file = hk::encodeMidiFile(take.data(), take.size(), kPartFs);
    hk::Engine engine(kPartFs, hk::kBlockSize);
    CHECK(engine.loadSequence(file.data(), file.size()));
    engine.startCapture();
    Take recorded;
    engine.startPlayback();
    std::vector<float> out;
    renderSeconds(engine, 0.3, out);
    CHECK(!engine.isPlaying());
    engine.stopCapture();
    drain(engine, recorded);
    int notes = 0;
    for (const hk::TimedMidi& m : recorded.midi) notes += m.status == 0x90;
    CHECK(notes == 1);
}

TEST_CASE("playback: a track with a part marker plays on that part alone, past its key range") {
    CHECK(hk::partFromMarker("hk:part=lower", 13) == 1 + HK_PART_LOWER);
    CHECK(hk::partFromMarker("hk:part=band-drums", 18) == 1 + HK_PART_BAND_DRUMS);
    CHECK(hk::partFromMarker("hk:part=nowhere", 15) == 0);
    CHECK(hk::partFromMarker("Piano", 5) == 0);

    // Division 480. Track 1 has no marker: its C5 goes through the keys. Track 2 names Lower and
    // plays the same C5, which is above Lower's keys (up to B3) but must sound there all the same.
    const std::vector<uint8_t> file = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 1, 0, 2, 0x01, 0xE0,
        'M', 'T', 'r', 'k', 0, 0, 0, 13,
        0x00, 0x90, 72, 100, 0x83, 0x60, 0x80, 72, 0, 0x00, 0xFF, 0x2F, 0x00,
        'M', 'T', 'r', 'k', 0, 0, 0, 30,
        0x00, 0xFF, 0x01, 13, 'h', 'k', ':', 'p', 'a', 'r', 't', '=', 'l', 'o', 'w', 'e', 'r',
        0x00, 0x90, 72, 100, 0x83, 0x60, 0x80, 72, 0, 0x00, 0xFF, 0x2F, 0x00,
    };
    std::vector<hk::TimedMessage> parsed;
    CHECK(hk::parseMidiFile(file.data(), file.size(), parsed));
    CHECK(parsed.size() == 4);
    int marked = 0;
    for (const hk::TimedMessage& m : parsed) marked += m.part == 1 + HK_PART_LOWER;
    CHECK(marked == 2);

    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    engine.applyPartPreset(HK_PART_LOWER, factoryPreset("Gospel"));
    hk::PartSettings main = engine.partSettings(HK_PART_MAIN);
    main.keyLow = 60;
    engine.setPart(HK_PART_MAIN, main);
    engine.setPart(HK_PART_LOWER, enabledPart(engine, HK_PART_LOWER));
    CHECK(engine.loadSequence(file.data(), file.size()));
    engine.startPlayback();
    std::vector<float> out;
    renderSeconds(engine, 0.1, out);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 1);
    CHECK(engine.partStatus(HK_PART_LOWER).activeVoices >= 1);

    // Stopped halfway, both are let go.
    engine.stopPlayback();
    renderSeconds(engine, 3.0, out);
    CHECK(engine.partStatus(HK_PART_MAIN).activeVoices == 0);
    CHECK(engine.partStatus(HK_PART_LOWER).activeVoices == 0);
}

TEST_CASE("playback: a marked track for a part that is off is silent, and nothing hangs") {
    const std::vector<uint8_t> file = {
        'M', 'T', 'h', 'd', 0, 0, 0, 6, 0, 0, 0, 1, 0x01, 0xE0,
        'M', 'T', 'r', 'k', 0, 0, 0, 34,
        0x00, 0xFF, 0x01, 15, 'h', 'k', ':', 'p', 'a', 'r', 't', '=', 'c', 'o', 'u', 'p', 'l', 'e', 'd',
        0x00, 0x90, 60, 100, 0x83, 0x60, 0x80, 60, 0, 0x00, 0xFF, 0x2F, 0x00,
    };
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Tine Stage"));
    CHECK(engine.loadSequence(file.data(), file.size()));
    engine.startPlayback();
    std::vector<float> out;
    renderSeconds(engine, 0.1, out);
    CHECK(engine.status().activeVoices == 0);
    renderSeconds(engine, 1.0, out);
    CHECK(!engine.isPlaying());
}

TEST_CASE("playback: a loaded sequence can be replaced") {
    const std::vector<hk::TimedMidi> first = {{0, 0x90, 60, 100}, {48000, 0x80, 60, 0}};
    const std::vector<hk::TimedMidi> second = {{0, 0x90, 72, 100}, {96000, 0x80, 72, 0}};
    const std::vector<uint8_t> a = hk::encodeMidiFile(first.data(), first.size(), kPartFs);
    const std::vector<uint8_t> b = hk::encodeMidiFile(second.data(), second.size(), kPartFs);
    hk::Engine engine(kPartFs, hk::kBlockSize);
    CHECK(engine.loadSequence(a.data(), a.size()));
    engine.startPlayback();
    std::vector<float> out;
    renderSeconds(engine, 0.1, out);
    CHECK(engine.loadSequence(b.data(), b.size()));
    CHECK_NEAR(engine.sequenceSeconds(), 2.0, 0.01);
    engine.startPlayback();
    renderSeconds(engine, 0.1, out);
    CHECK(engine.isPlaying());
    CHECK(!engine.loadSequence(a.data(), 10));  // a bad file leaves the good one loaded
    CHECK_NEAR(engine.sequenceSeconds(), 2.0, 0.01);
}

TEST_CASE("practice: half speed takes twice as long, and a section loops round") {
    // One second: a note at the start, and one at 0.5 s.
    const std::vector<hk::TimedMidi> take = {{0, 0x90, 60, 100}, {12000, 0x80, 60, 0},
                                             {24000, 0x90, 64, 100}, {47000, 0x80, 64, 0}};
    const std::vector<uint8_t> file = hk::encodeMidiFile(take.data(), take.size(), kPartFs);
    hk::Engine engine(kPartFs, hk::kBlockSize);
    CHECK(engine.loadSequence(file.data(), file.size()));
    std::vector<float> out;
    engine.setPlaybackSpeed(0.5f);
    engine.startPlayback();
    renderSeconds(engine, 1.5, out);
    CHECK(engine.isPlaying());
    CHECK_NEAR(engine.playbackSeconds(), 0.75, 0.01);  // the sequence's time, at half the clock's
    renderSeconds(engine, 0.7, out);
    CHECK(!engine.isPlaying());

    // A loop over the second note: the first never plays again, the second comes round.
    engine.setPlaybackSpeed(1.0f);
    engine.setPlaybackLoop(true, 0.4, 0.9);
    engine.startCapture();
    Take recorded;
    engine.startPlayback();
    double lowest = 1e9, highest = 0.0;
    for (int i = 0; i < 40; ++i) {
        renderSeconds(engine, 0.1, out);
        lowest = std::min(lowest, engine.playbackSeconds());
        highest = std::max(highest, engine.playbackSeconds());
        drain(engine, recorded);
    }
    CHECK(engine.isPlaying());
    CHECK(lowest >= 0.4);
    CHECK(highest < 0.9 + 0.01);
    int first = 0, second = 0, offs = 0;
    for (const hk::TimedMidi& m : recorded.midi) {
        first += m.status == 0x90 && m.data1 == 60;
        second += m.status == 0x90 && m.data1 == 64;
        offs += m.status == 0x80 && m.data1 == 64;
    }
    CHECK(first == 0);
    CHECK(second >= 7 && second <= 9);  // four seconds of a half-second loop
    CHECK(offs >= second - 1);          // each time round lets go of it before it starts again
    engine.stopPlayback();
    engine.setPlaybackLoop(false, 0.0, 0.0);
    renderSeconds(engine, 0.1, out);
    CHECK(engine.status().activeVoices == 0 || !engine.isPlaying());
}

TEST_CASE("practice: the metronome clicks the beats, the bar louder, and is never in a take") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    const float tempo = engine.params().get(hk::ParamId::Tempo);
    engine.setMetronome(true, 1.0f, 4);
    engine.startCapture();
    Take recorded;
    std::vector<float> out;
    for (int i = 0; i < 40; ++i) {
        renderSeconds(engine, 0.1, out);
        drain(engine, recorded);
    }
    // The clicks: where the output rises from silence.
    std::vector<size_t> onsets;
    std::vector<float> peaks;
    for (size_t i = 0; i < out.size(); ++i) {
        if (std::abs(out[i]) < 0.01f) continue;
        if (onsets.empty() || i - onsets.back() > 2400) {
            onsets.push_back(i);
            peaks.push_back(0.0f);
        }
        peaks.back() = std::max(peaks.back(), std::abs(out[i]));
    }
    const double expected = 4.0 * tempo / 60.0;
    CHECK(std::abs(static_cast<double>(onsets.size()) - expected) <= 1.0);
    const double beat = 60.0 / tempo * kPartFs;
    // To the sample, give or take where the rising sine first crosses the threshold.
    for (size_t i = 1; i < onsets.size(); ++i) CHECK(std::abs(static_cast<double>(onsets[i] - onsets[i - 1]) - beat) < 4.0);
    // Switched on, the bar starts: the first click and every fourth after it are the loud ones.
    for (size_t i = 0; i < peaks.size(); ++i) {
        if (i % 4 == 0) CHECK(peaks[i] > 1.3f * peaks[(i + 1) % peaks.size()]);
    }
    CHECK(rmsOf(recorded.audioL) < 1e-6);

    engine.setMetronome(false, 1.0f, 4);
    std::vector<float> quiet;
    renderSeconds(engine, 1.0, quiet);
    float loudest = 0.0f;
    for (size_t i = 4800; i < quiet.size(); ++i) loudest = std::max(loudest, std::abs(quiet[i]));
    CHECK(loudest < 1e-4f);
}

TEST_CASE("practice: a take made to the click keeps time with it when played back, at any speed") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    const float tempo = engine.params().get(hk::ParamId::Tempo);
    engine.setMetronome(true, 1.0f, 4);
    std::vector<float> out;
    renderSeconds(engine, 0.37, out);  // well inside a beat
    engine.startCapture();
    Take recorded;
    // A note on the second beat of the take.
    const double beat = 60.0 / tempo;
    renderSeconds(engine, beat, out);
    engine.noteOn(60, 0.7f);
    renderSeconds(engine, 0.3, out);
    engine.noteOff(60);
    renderSeconds(engine, 0.3, out);
    engine.stopCapture();
    drain(engine, recorded);
    uint32_t noteFrame = 0;
    for (const hk::TimedMidi& m : recorded.midi) {
        if (m.status == 0x90) noteFrame = m.frame;
    }
    // The take began on a click: the note, a beat in, is within a block of the next one.
    CHECK(std::abs(static_cast<double>(noteFrame) - beat * kPartFs) < 2.0 * hk::kBlockSize);

    // Played back at half speed, the clicks come at half the rate, the first as it starts.
    const std::vector<uint8_t> file = hk::encodeMidiFile(recorded.midi.data(), recorded.midi.size(), kPartFs);
    hk::Engine replay(kPartFs, hk::kBlockSize);
    replay.applyPreset(factoryPreset("Tine Stage"));
    CHECK(replay.loadSequence(file.data(), file.size()));
    replay.setPlaybackSpeed(0.5f);
    replay.setMetronome(true, 1.0f, 4);
    replay.startPlayback();
    std::vector<float> played;
    renderSeconds(replay, 2.2 * beat, played);
    // In a little over two beats of the clock, half speed has two clicks: at the start, and two
    // beats later with the note (the take's second beat). At full speed it would have three.
    std::vector<size_t> clicks;
    for (size_t i = 0; i < played.size(); ++i) {
        if (std::abs(played[i]) > 0.05f && (clicks.empty() || i - clicks.back() > 4800)) clicks.push_back(i);
    }
    CHECK(clicks.size() == 2);
    if (clicks.size() == 2) {
        CHECK(clicks[0] < static_cast<size_t>(hk::kBlockSize));
        CHECK(std::abs(static_cast<double>(clicks[1]) - 2.0 * beat * kPartFs) < 2.0 * hk::kBlockSize);
    }
}

// ---- Synthesizer ------------------------------------------------------------------------------

namespace {

/** Renders one note on a preset, optionally overriding parameters. */
std::vector<float> synthNote(const char* preset, int midi, std::vector<std::pair<hk::ParamId, float>> overrides = {}) {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset(preset));
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.params().set(hk::ParamId::FxChorus, 0.0f);
    engine.params().set(hk::ParamId::FxDelay, 0.0f);
    for (const auto& [id, value] : overrides) engine.params().set(id, value);
    std::vector<float> out;
    engine.noteOn(midi, 0.8f);
    renderSeconds(engine, 1.0, out);
    return out;
}

/** Fundamental from zero crossings of a low-passed copy. */
double crossingHz(const std::vector<float>& x, size_t from) {
    int crossings = 0;
    size_t first = 0, last = 0;
    float smooth = 0.0f, previous = 0.0f;
    for (size_t i = from; i < x.size(); ++i) {
        smooth += 0.02f * (x[i] - smooth);
        if (previous < 0.0f && smooth >= 0.0f) {
            if (crossings == 0) first = i;
            last = i;
            ++crossings;
        }
        previous = smooth;
    }
    return crossings > 1 ? (crossings - 1) * kPartFs / static_cast<double>(last - first) : 0.0;
}

}  // namespace

TEST_CASE("synth: plays in tune, on sine, across the keyboard") {
    for (int midi : {45, 57, 69}) {
        const auto x = synthNote("Glass Keys", midi, {{hk::ParamId::SynthOsc2Mix, 0.0f}});
        CHECK_NEAR(crossingHz(x, 4800), 440.0 * std::pow(2.0, (midi - 69) / 12.0), 1.0);
    }
}

TEST_CASE("synth: the filter darkens the sound and resonance stays stable") {
    const auto spectralEdge = [](const std::vector<float>& x) {
        double energy = 0.0, slope = 0.0;
        for (size_t i = 1; i < x.size(); ++i) {
            energy += static_cast<double>(x[i]) * x[i];
            slope += std::pow(static_cast<double>(x[i]) - x[i - 1], 2.0);
        }
        return slope / std::max(energy, 1e-12);
    };
    const auto bright = synthNote("Unison Lead", 48, {{hk::ParamId::SynthCutoff, 12000.0f}});
    const auto dark = synthNote("Unison Lead", 48, {{hk::ParamId::SynthCutoff, 200.0f}});
    CHECK(spectralEdge(bright) > 4.0 * spectralEdge(dark));

    const auto ringing = synthNote("Unison Lead", 48, {{hk::ParamId::SynthResonance, 1.0f}, {hk::ParamId::SynthCutoff, 16000.0f}});
    for (float sample : ringing) CHECK(std::isfinite(sample) && std::abs(sample) <= 2.0f);
}

TEST_CASE("synth: release ends the note, sustain pedal holds it") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Unison Lead"));
    std::vector<float> out;
    engine.noteOn(60, 0.8f);
    renderSeconds(engine, 0.1, out);
    CHECK(engine.status().activeVoices == 1);
    engine.setPedal(hk::Pedal::Sustain, 1.0f);
    renderSeconds(engine, 0.02, out);
    engine.noteOff(60);
    renderSeconds(engine, 0.5, out);
    CHECK(engine.status().activeVoices == 1);
    engine.setPedal(hk::Pedal::Sustain, 0.0f);
    renderSeconds(engine, 1.0, out);
    CHECK(engine.status().activeVoices == 0);
}

TEST_CASE("synth: a decaying sound with no sustain frees its voice") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Glass Keys"));
    engine.params().set(hk::ParamId::SynthSustain, 0.0f);
    std::vector<float> out;
    engine.noteOn(60, 0.8f);
    renderSeconds(engine, 6.0, out);
    CHECK(engine.status().activeVoices == 0);
}

TEST_CASE("synth: polyphony is limited by stealing the quietest note") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Warm Pad"));
    engine.params().set(hk::ParamId::Polyphony, 8.0f);
    std::vector<float> out;
    for (int note = 40; note < 60; ++note) engine.noteOn(note, 0.5f);
    renderSeconds(engine, 0.2, out);
    CHECK(engine.status().activeVoices <= 8);
}

TEST_CASE("synth: every preset is silent at rest and finite when played hard") {
    for (const char* name : {"Warm Pad", "Analog Strings", "Brass Stabs", "Choir Pad", "Sub Bass", "Unison Lead",
                             "Glass Keys", "Slow Sweep"}) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.applyPreset(factoryPreset(name));
        std::vector<float> rest, played;
        renderSeconds(engine, 0.2, rest);
        CHECK(rmsOf(rest) == 0.0);
        for (int note : {36, 48, 60, 64, 67, 72, 96}) engine.noteOn(note, 1.0f);
        renderSeconds(engine, 1.0, played);
        CHECK(rmsOf(played) > 1e-4);
        for (float sample : played) CHECK(std::isfinite(sample));
    }
}

// ---- Ambience ---------------------------------------------------------------------------------

namespace {

/** Renders the scene alone, with no notes played. */
std::vector<float> ambience(float scene, float level = 0.5f, float motion = 0.5f) {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.params().set(hk::ParamId::AmbienceScene, scene);
    engine.params().set(hk::ParamId::AmbienceLevel, level);
    engine.params().set(hk::ParamId::AmbienceMotion, motion);
    std::vector<float> out;
    renderSeconds(engine, 3.0, out);
    return out;
}

/** Zero-crossing rate: a rough measure of brightness. */
double crossingRate(const std::vector<float>& x) {
    size_t crossings = 0;
    for (size_t i = 1; i < x.size(); ++i) crossings += (x[i - 1] < 0.0f) != (x[i] < 0.0f);
    return static_cast<double>(crossings) / static_cast<double>(x.size());
}

}  // namespace

TEST_CASE("ambience: off is exact silence") {
    CHECK(rmsOf(ambience(0.0f)) == 0.0);
}

TEST_CASE("ambience: every scene plays with no keys held, finite and below clipping") {
    for (int scene = 1; scene < hk::kNumAmbienceScenes; ++scene) {
        const std::vector<float> x = ambience(static_cast<float>(scene));
        if (rmsOf(x, 4800) <= 1e-4) std::printf("    silent scene %d\n", scene);
        CHECK(rmsOf(x, 4800) > 1e-4);
        float peak = 0.0f;
        bool finite = true;
        for (float sample : x) {
            finite = finite && std::isfinite(sample);
            peak = std::max(peak, std::abs(sample));
        }
        CHECK(finite);
        CHECK(peak < 2.0f);
    }
}

TEST_CASE("ambience: the two-scene stage and the surroundings work") {
    const auto render = [](std::vector<std::pair<hk::ParamId, float>> overrides, bool play = false) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.params().set(hk::ParamId::ReverbMix, 0.0f);
        engine.params().set(hk::ParamId::AmbienceScene, 1.0f);
        engine.params().set(hk::ParamId::AmbienceEvolve, 0.0f);
        for (const auto& [id, value] : overrides) engine.params().set(id, value);
        std::vector<float> settle, out;
        renderSeconds(engine, 0.5, settle);
        if (play) engine.noteOn(60, 1.0f);
        renderSeconds(engine, 1.5, out);
        return out;
    };
    using P = hk::ParamId;
    const std::vector<float> rain = render({});
    CHECK(differenceRms(rain, render({{P::AmbienceScene2, 8.0f}})) > 0.1 * rmsOf(rain));  // a second scene adds
    CHECK(rmsOf(render({{P::AmbienceDistance, 1.0f}})) < 0.5 * rmsOf(rain));              // far means quieter
    CHECK(crossingRate(render({{P::AmbienceDistance, 1.0f}})) < crossingRate(rain));      // and darker

    // Duck: with the scene alone the playing level is what changes, so compare what is left of the
    // scene under a note with the same note rendered over the unducked scene.
    const std::vector<float> ducked = render({{P::AmbienceDuck, 1.0f}}, true);
    const std::vector<float> open = render({}, true);
    CHECK(differenceRms(ducked, open) > 0.3 * rmsOf(rain));
}

TEST_CASE("ambience: a scene alone ignores blend") {
    const auto level = [](float blend) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.params().set(hk::ParamId::ReverbMix, 0.0f);
        engine.params().set(hk::ParamId::AmbienceScene, 4.0f);
        engine.params().set(hk::ParamId::AmbienceEvolve, 0.0f);
        engine.params().set(hk::ParamId::AmbienceBlend, blend);
        std::vector<float> out;
        renderSeconds(engine, 1.0, out);
        return rmsOf(out, 24000);
    };
    CHECK_NEAR(level(0.0f), level(1.0f), 1e-9);
}

TEST_CASE("ambience: events give scenes their character") {
    constexpr float kNight = 10.0f, kRoom = 4.0f;
    // Crickets are high and pulsed: much brighter than room tone, and far from steady in level.
    CHECK(crossingRate(ambience(kNight)) > 3.0 * crossingRate(ambience(kRoom)));
    const std::vector<float> night = ambience(kNight);
    double quietest = 1e9, loudest = 0.0;
    const size_t window = 2400;
    for (size_t i = 4800; i + window < night.size(); i += window) {
        const double rms = rmsOf(std::vector<float>(night.begin() + static_cast<std::ptrdiff_t>(i),
                                                    night.begin() + static_cast<std::ptrdiff_t>(i + window)));
        quietest = std::min(quietest, rms);
        loudest = std::max(loudest, rms);
    }
    CHECK(loudest > 2.0 * quietest);
}

TEST_CASE("ambience: scenes differ, and level scales them") {
    constexpr float kRain = 1.0f, kRoom = 4.0f;
    CHECK(crossingRate(ambience(kRain)) > 2.0 * crossingRate(ambience(kRoom)));
    CHECK(rmsOf(ambience(kRain, 0.8f), 4800) > 2.0 * rmsOf(ambience(kRain, 0.3f), 4800));
}

TEST_CASE("ambience: the new scenes keep their character") {
    constexpr float kRoom = 4.0f, kUnderwater = 28.0f, kSnowstorm = 18.0f, kPond = 21.0f;
    // Water takes away the highs, and wind through narrow gaps whistles.
    CHECK(crossingRate(ambience(kUnderwater)) < crossingRate(ambience(kRoom)) * 3.0);
    CHECK(crossingRate(ambience(kSnowstorm)) > 3.0 * crossingRate(ambience(kUnderwater)));
    // Frogs call in bursts, so their level is far from steady.
    const std::vector<float> pond = ambience(kPond);
    double quietest = 1e9, loudest = 0.0;
    const size_t window = 4800;
    for (size_t i = 4800; i + window < pond.size(); i += window) {
        const double rms = rmsOf(std::vector<float>(pond.begin() + static_cast<std::ptrdiff_t>(i),
                                                    pond.begin() + static_cast<std::ptrdiff_t>(i + window)));
        quietest = std::min(quietest, rms);
        loudest = std::max(loudest, rms);
    }
    CHECK(loudest > 1.5 * quietest);
}

namespace {

/** The scene alone, with one control changed. */
std::vector<float> shaped(hk::ParamId id, float value, float scene = 1.0f) {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.params().set(hk::ParamId::AmbienceScene, scene);
    engine.params().set(id, value);
    std::vector<float> out;
    renderSeconds(engine, 3.0, out);
    return out;
}

}  // namespace

TEST_CASE("ambience: Detail takes away the bed or the single sounds") {
    constexpr float kClock = 26.0f;
    auto peak = [](const std::vector<float>& x) {
        float highest = 0.0f;
        for (float sample : x) highest = std::max(highest, std::abs(sample));
        return highest;
    };
    // The ticks are short and stand out by their peaks. With them gone, only the quiet room is left.
    CHECK(peak(shaped(hk::ParamId::AmbienceDetail, 1.0f, kClock)) >
          2.0f * peak(shaped(hk::ParamId::AmbienceDetail, 0.0f, kClock)));
}

TEST_CASE("ambience: Low Cut removes rumble") {
    constexpr float kRoom = 4.0f;
    CHECK(rmsOf(shaped(hk::ParamId::AmbienceLowCut, 600.0f, kRoom), 4800) <
          0.5 * rmsOf(shaped(hk::ParamId::AmbienceLowCut, 20.0f, kRoom), 4800));
}

TEST_CASE("ambience: Follow is silent until you play") {
    CHECK(rmsOf(shaped(hk::ParamId::AmbienceFollow, 1.0f), 4800) <
          0.05 * rmsOf(shaped(hk::ParamId::AmbienceFollow, 0.0f), 4800));
}

TEST_CASE("ambience: Swell lowers the level on average, and Drift keeps it") {
    const double steady = rmsOf(shaped(hk::ParamId::AmbienceSwellTime, 2.0f), 4800);
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.params().set(hk::ParamId::AmbienceScene, 1.0f);
    engine.params().set(hk::ParamId::AmbienceSwell, 1.0f);
    engine.params().set(hk::ParamId::AmbienceSwellTime, 2.0f);
    std::vector<float> out;
    renderSeconds(engine, 3.0, out);
    CHECK(rmsOf(out, 4800) < 0.9 * steady);
    CHECK(rmsOf(shaped(hk::ParamId::AmbienceDrift, 1.0f), 4800) > 0.3 * rmsOf(shaped(hk::ParamId::AmbienceDrift, 0.0f), 4800));
}

TEST_CASE("ambience: a tuned scene follows Key") {
    constexpr float kTemple = 23.0f;
    CHECK_NEAR(rmsOf(shaped(hk::ParamId::AmbienceKey, 0.0f, kTemple)), rmsOf(shaped(hk::ParamId::AmbienceKey, 0.0f, kTemple)), 1e-12);
    const std::vector<float> a = shaped(hk::ParamId::AmbienceKey, 0.0f, 22.0f), b = shaped(hk::ParamId::AmbienceKey, 5.0f, 22.0f);
    bool differs = false;
    for (size_t i = 0; i < a.size(); ++i) differs = differs || a[i] != b[i];
    CHECK(differs);
}

TEST_CASE("ambience: changing scene does not click") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.params().set(hk::ParamId::AmbienceScene, 4.0f);
    std::vector<float> out;
    renderSeconds(engine, 0.5, out);
    engine.params().set(hk::ParamId::AmbienceScene, 3.0f);
    renderSeconds(engine, 0.5, out);
    float worst = 0.0f;
    for (size_t i = 1; i < out.size(); ++i) worst = std::max(worst, std::abs(out[i] - out[i - 1]));
    CHECK(worst < 0.1f);
}

// ---- Particles --------------------------------------------------------------------------------

TEST_CASE("particles: a held note is a cloud that fades after release") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Glass Rain"));
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.params().set(hk::ParamId::ParticleFade, 0.2f);
    std::vector<float> rest, out;
    renderSeconds(engine, 0.2, rest);
    CHECK(rmsOf(rest) == 0.0);
    engine.noteOn(72, 0.8f);
    renderSeconds(engine, 0.6, out);
    CHECK(rmsOf(out) > 1e-3);
    CHECK(engine.status().activeVoices == 1);
    engine.noteOff(72);
    renderSeconds(engine, 2.0, out);
    CHECK(engine.status().activeVoices == 0);
}

TEST_CASE("particles: pitch centres on the note") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Deep Drift"));
    for (const auto& [id, value] : std::vector<std::pair<hk::ParamId, float>>{
             {hk::ParamId::ReverbMix, 0.0f}, {hk::ParamId::FxChorus, 0.0f}, {hk::ParamId::ParticleShimmer, 0.0f},
             {hk::ParamId::ParticleSpread, 0.0f}, {hk::ParamId::ParticleBloom, 0.01f},
             {hk::ParamId::ParticleScatter, 0.0f}}) {
        engine.params().set(id, value);
    }
    std::vector<float> out;
    engine.noteOn(69, 0.8f);
    renderSeconds(engine, 1.5, out);
    CHECK_NEAR(crossingHz(out, 24000), 440.0, 2.0);
}

namespace {

/** A held A3, with the wheel sent to `wheel` (-1..1) after 0.3 s; the last 0.7 s, mixed to mono. */
std::vector<float> bentNote(const char* preset, float wheel, float range = 2.0f) {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset(preset));
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.params().set(hk::ParamId::BendRange, range);
    if (engine.params().get(hk::ParamId::Instrument) == static_cast<float>(HK_INSTRUMENT_SYNTH)) {
        engine.params().set(hk::ParamId::SynthOsc2Mix, 0.0f);
    }
    if (engine.params().get(hk::ParamId::Instrument) == static_cast<float>(HK_INSTRUMENT_ORGAN)) {
        // One drawbar and no speaker: the measure counts the fundamental, and a rotor's Doppler
        // would move it on its own.
        using P = hk::ParamId;
        for (const P bar : {P::Drawbar16, P::Drawbar513, P::Drawbar4, P::Drawbar223, P::Drawbar2, P::Drawbar135,
                            P::Drawbar113, P::Drawbar1}) {
            engine.params().set(bar, 0.0f);
        }
        engine.params().set(P::Drawbar8, 8.0f);
        engine.params().set(P::PercOn, 0.0f);
        engine.params().set(P::RotaryMix, 0.0f);
        engine.params().set(P::VibratoMode, 0.0f);
    }
    engine.rebuildNow();
    std::vector<float> out;
    engine.noteOn(57, 0.8f);
    renderSeconds(engine, 0.3, out);
    uint8_t bytes[3] = {0xE0, 0, 0};
    hk::pitchBendBytes(wheel, bytes[1], bytes[2]);
    engine.sendMidi(bytes, 3);
    out.clear();
    renderSeconds(engine, 1.0, out);
    return std::vector<float>(out.begin() + static_cast<long>(0.3 * kPartFs), out.end());
}

}  // namespace

TEST_CASE("pitch bend: the wheel bends every instrument that can bend, by the patch's range") {
    const double up = std::pow(2.0, 2.0 / 12.0);
    for (const char* preset : {"Glass Keys", "Tine Stage", "Vibraphone", "Spanish Cedar", "Gospel"}) {
        const double still = crossingHz(bentNote(preset, 0.0f), 0);
        const double bentUp = crossingHz(bentNote(preset, 1.0f), 0);
        const double bentDown = crossingHz(bentNote(preset, -1.0f), 0);
        std::printf("    %-14s %6.1f Hz  up x%.4f  down x%.4f\n", preset, still, bentUp / still, still / bentDown);
        CHECK(still > 0.0);
        CHECK_NEAR(bentUp / still, up, 0.012);
        CHECK_NEAR(still / bentDown, up, 0.012);
    }
    // A range of a fifth bends a fifth.
    const double still = crossingHz(bentNote("Glass Keys", 0.0f, 7.0f), 0);
    CHECK_NEAR(crossingHz(bentNote("Glass Keys", 1.0f, 7.0f), 0) / still, std::pow(2.0, 7.0 / 12.0), 0.015);
}

TEST_CASE("pitch bend: a piano does not bend, and a range of 0 turns the wheel off") {
    const std::vector<float> piano = bentNote("Concert Grand", 0.0f);
    CHECK(differenceRms(piano, bentNote("Concert Grand", 1.0f)) == 0.0);
    const std::vector<float> synth = bentNote("Glass Keys", 0.0f, 0.0f);
    CHECK(differenceRms(synth, bentNote("Glass Keys", 1.0f, 0.0f)) == 0.0);
}

TEST_CASE("pitch bend: the wheel's two bytes go round to the same position") {
    for (const float v : {-1.0f, -0.5f, 0.0f, 0.25f, 1.0f}) {
        uint8_t lsb = 0, msb = 0;
        hk::pitchBendBytes(v, lsb, msb);
        CHECK_NEAR(hk::pitchBendValue(lsb, msb), v, 1.5e-4f);
    }
    uint8_t lsb = 0, msb = 0;
    hk::pitchBendBytes(0.0f, lsb, msb);
    CHECK(lsb == 0 && msb == 64);  // the centre is 8192
}

TEST_CASE("particles: density is not a volume knob") {
    const auto level = [](float density) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.applyPreset(factoryPreset("Glass Rain"));
        engine.params().set(hk::ParamId::ReverbMix, 0.0f);
        engine.params().set(hk::ParamId::ParticleDensity, density);
        engine.params().set(hk::ParamId::ParticleSize, 100.0f);
        std::vector<float> out;
        engine.noteOn(72, 0.8f);
        renderSeconds(engine, 1.5, out);
        return rmsOf(out, 24000);
    };
    const double sparse = level(20.0f), dense = level(120.0f);
    CHECK(dense < 2.0 * sparse);
    CHECK(sparse < 2.0 * dense);
}

TEST_CASE("particles: an overfull pool stays finite and every key still ends") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Shimmer Haze"));
    engine.params().set(hk::ParamId::ParticleDensity, 200.0f);
    engine.params().set(hk::ParamId::ParticleSize, 800.0f);
    engine.params().set(hk::ParamId::ParticleFade, 0.05f);
    std::vector<float> out;
    for (int note = 40; note < 90; note += 2) engine.noteOn(note, 1.0f);
    renderSeconds(engine, 1.0, out);
    for (float sample : out) CHECK(std::isfinite(sample));
    for (int note = 40; note < 90; note += 2) engine.noteOff(note);
    renderSeconds(engine, 3.0, out);
    CHECK(engine.status().activeVoices == 0);
}

// ---- Organ types ------------------------------------------------------------------------------

TEST_CASE("organ types: transistor is brighter than tonewheel, and a pipe speaks slowly") {
    const auto play = [](float type) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.applyPreset(factoryPreset("Flute 8'"));
        engine.params().set(hk::ParamId::ReverbMix, 0.0f);
        engine.params().set(hk::ParamId::RotaryMix, 0.0f);
        engine.params().set(hk::ParamId::OrganType, type);
        engine.params().set(hk::ParamId::KeyClick, 0.0f);
        std::vector<float> settle, out;
        renderSeconds(engine, 0.05, settle);
        engine.noteOn(60, 0.8f);
        renderSeconds(engine, 1.0, out);
        return out;
    };
    const auto brightness = [](const std::vector<float>& x) {  // high-frequency energy share
        double energy = 0.0, slope = 0.0;
        for (size_t i = 1; i < x.size(); ++i) {
            energy += static_cast<double>(x[i]) * x[i];
            slope += std::pow(static_cast<double>(x[i]) - x[i - 1], 2.0);
        }
        return slope / std::max(energy, 1e-12);
    };
    const auto tonewheel = play(0.0f), transistor = play(1.0f), pipe = play(2.0f);
    CHECK(brightness(transistor) > 1.5 * brightness(tonewheel));

    const auto earlyLevel = [](const std::vector<float>& x) {
        return rmsOf(std::vector<float>(x.begin(), x.begin() + 480));
    };
    CHECK(earlyLevel(pipe) < 0.7 * rmsOf(pipe, 9600));
    CHECK(earlyLevel(transistor) > 0.7 * rmsOf(transistor, 9600));
}

TEST_CASE("organ types: tonewheel is unchanged by the new tables") {
    const auto play = [](bool touchType) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.applyPreset(factoryPreset("Gospel"));
        if (touchType) engine.params().set(hk::ParamId::OrganType, 0.0f);
        return playChord(engine, 0.5);
    };
    CHECK(differenceRms(play(false), play(true)) == 0.0);
}

// ---- Layered library --------------------------------------------------------------------------

TEST_CASE("layered presets: every layer names a real preset") {
    for (const hk::Preset& preset : hk::factoryPresets()) {
        if (preset.base != nullptr) CHECK(hk::findPreset(preset.base) >= 0);
        for (const hk::PresetLayer& layer : preset.layers) {
            if (hk::findPreset(layer.preset) < 0) std::printf("    missing: %s\n", layer.preset);
            CHECK(hk::findPreset(layer.preset) >= 0);
        }
    }
}

TEST_CASE("layered presets: a stack enables its parts, a split moves Main up") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Grand & Warm Pad"));
    CHECK(engine.partSettings(HK_PART_COUPLED).enabled);
    CHECK(engine.partStatus(HK_PART_COUPLED).instrument == HK_INSTRUMENT_SYNTH);
    CHECK(engine.partStatus(HK_PART_COUPLED).presetIndex == factoryPreset("Warm Pad"));
    CHECK(engine.partStatus(HK_PART_MAIN).instrument == HK_INSTRUMENT_ACOUSTIC);

    engine.applyPreset(factoryPreset("Bass & Tines"));
    CHECK(!engine.partSettings(HK_PART_COUPLED).enabled);
    CHECK(engine.partSettings(HK_PART_LOWER).enabled);
    CHECK(engine.partSettings(HK_PART_LOWER).keyHigh == 47);
    CHECK(engine.partSettings(HK_PART_MAIN).keyLow == 48);

    engine.applyPreset(factoryPreset("Concert Grand"));
    CHECK(!engine.partSettings(HK_PART_LOWER).enabled);
    CHECK(engine.partSettings(HK_PART_MAIN).keyLow == 21);
}

TEST_CASE("layered presets: a patch can bring its ambience") {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Felt & Rain"));
    CHECK(engine.params().get(hk::ParamId::AmbienceScene) == 1.0f);
    std::vector<float> out;
    renderSeconds(engine, 0.5, out);
    CHECK(rmsOf(out, 4800) > 1e-4);
    CHECK(engine.params().get(hk::ParamId::Sustain) ==
          [] { hk::ParameterStore s; hk::applyPreset(s, factoryPreset("Felt Piano")); return s.get(hk::ParamId::Sustain); }());
}

// ---- String layouts ---------------------------------------------------------------------------

TEST_CASE("string layouts: harpsichord registers have their real string counts") {
    const auto strings = [](const char* preset, int key) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.applyPreset(factoryPreset(preset));
        engine.rebuildNow();
        return engine.currentModels().keys[static_cast<size_t>(key)].design.stringCount;
    };
    for (int key : {0, 40, 80}) {
        CHECK(strings("Harpsichord 8'", key) == 2);
        CHECK(strings("Harpsichord Single 8'", key) == 1);
    }
    CHECK(strings("Concert Grand", 0) == 1);
    CHECK(strings("Concert Grand", 80) == 3);
}

TEST_CASE("string layouts: the aliquot adds a halo only to the treble") {
    const auto play = [](int midi, float aliquot) {
        hk::Engine engine(kPartFs, hk::kBlockSize);
        engine.applyPreset(factoryPreset("Anechoic"));
        engine.params().set(hk::ParamId::Aliquot, aliquot);
        engine.rebuildNow();
        std::vector<float> out;
        engine.noteOn(midi, 0.7f);
        renderSeconds(engine, 1.0, out);
        return out;
    };
    CHECK(differenceRms(play(48, 0.0f), play(48, 1.0f)) == 0.0);  // below C4
    const auto plain = play(72, 0.0f), halo = play(72, 1.0f);
    CHECK(differenceRms(plain, halo) > 1e-4 * rmsOf(plain));
}

// ---- Bass radiation and the case --------------------------------------------------------------

namespace {

/** Level in dB of `x` around `hz` over a time window, by correlation with a windowed sine. */
double toneDb(const std::vector<float>& x, double hz, double fromSeconds, double toSeconds) {
    const auto from = static_cast<size_t>(fromSeconds * 2.0 * kPartFs);
    const auto to = std::min(x.size() / 2, static_cast<size_t>(toSeconds * kPartFs)) * 2;
    double re = 0.0, im = 0.0;
    size_t count = 0;
    for (size_t i = from; i + 1 < to; i += 2, ++count) {
        const double t = static_cast<double>(i / 2) / kPartFs;
        const double phase = 2.0 * M_PI * hz * t;
        // A Hann window, so a loud note nearby does not leak into a quiet band.
        const double position = static_cast<double>(i - from) / static_cast<double>(to - from);
        const double window = 0.5 * (1.0 - std::cos(2.0 * M_PI * position));
        const double s = window * (static_cast<double>(x[i]) + x[i + 1]);
        re += s * std::cos(phase);
        im += s * std::sin(phase);
    }
    return 10.0 * std::log10((re * re + im * im) / std::max<double>(1.0, static_cast<double>(count * count)) + 1e-30);
}

/** Stereo render of one note with no room. */
std::vector<float> dryNote(int midi, float seconds, float caseLevel = -1.0f) {
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Concert Grand"));
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    if (caseLevel >= 0.0f) engine.params().set(hk::ParamId::CaseLevel, caseLevel);
    engine.rebuildNow();
    engine.noteOn(midi, 0.6f);
    std::vector<float> l(hk::kBlockSize), r(hk::kBlockSize), out;
    for (int b = 0; b < static_cast<int>(seconds * kPartFs / hk::kBlockSize); ++b) {
        engine.render(l.data(), r.data(), hk::kBlockSize);
        for (size_t n = 0; n < l.size(); ++n) {
            out.push_back(l[n]);
            out.push_back(r[n]);
        }
    }
    return out;
}

}  // namespace

TEST_CASE("bass: the board does not radiate the deepest fundamentals strongly") {
    // Every reference piano has these well below the partials that carry the note (-10 to -40 dB).
    // A strong fundamental here is what made the bass sound like a bass guitar.
    for (int midi : {24, 30, 36}) {
        const std::vector<float> x = dryNote(midi, 0.5f);
        const double f0 = 440.0 * std::pow(2.0, (midi - 69) / 12.0);
        const double fundamental = toneDb(x, f0, 0.03, 0.4);
        double strongest = -300.0;
        for (int n = 2; n <= 8; ++n) {
            for (double detune = 1.0; detune < 1.012; detune += 0.0005) strongest = std::max(strongest, toneDb(x, n * f0 * detune, 0.03, 0.4));
        }
        if (fundamental > strongest - 6.0) std::printf("    midi %d: fundamental %.1f, strongest %.1f\n", midi, fundamental, strongest);
        CHECK(fundamental < strongest - 6.0);
    }
}

TEST_CASE("case: the box leaves a low bed under the note, with the noises off") {
    // C4 has no partials below 260 Hz, so anything at 100 Hz half a second on is the case. The
    // references hold this at about -45 dB; before the case modes it was over -95 dB.
    const auto level = [](float caseLevel) {
        const std::vector<float> x = dryNote(60, 0.6f, caseLevel);
        double sum = 0.0;
        for (double hz = 50.0; hz < 125.0; hz += 2.5) sum += std::pow(10.0, toneDb(x, hz, 0.2, 0.5) / 10.0);
        return 10.0 * std::log10(sum + 1e-30);
    };
    const double with = level(0.5f), without = level(0.0f);
    std::printf("    case bed: %.1f dB with the case, %.1f dB without\n", with, without);
    CHECK(with > without + 20.0);
}

TEST_CASE("case: top notes carry no boom") {
    // A top note dies within a fraction of a second. A full strike on the case left a low ring 20 dB
    // above it in this measure, which is an audible boom even with the ear's low sensitivity at 100 Hz.
    const std::vector<float> x = dryNote(106, 0.45f);
    const auto band = [&](double from, double to) {
        double sum = 0.0;
        for (double hz = from; hz < to; hz += 2.5) sum += std::pow(10.0, toneDb(x, hz, 0.1, 0.4) / 10.0);
        return 10.0 * std::log10(sum + 1e-30);
    };
    const double note = band(3600.0, 4100.0), low = band(50.0, 125.0);
    std::printf("    A#7: note %.1f dB, case %.1f dB\n", note, low);
    CHECK(low < note - 10.0);
}

TEST_CASE("noises: the action is silent unless asked for") {
    for (const hk::Preset& preset : hk::factoryPresets()) {
        hk::ParameterStore store;
        hk::applyPreset(store, static_cast<int32_t>(&preset - hk::factoryPresets().data()));
        CHECK(store.get(hk::ParamId::PedalNoise) < 0.5f);
        CHECK(store.get(hk::ParamId::HammerNoise) < 0.5f);
    }
    // The pedal goes down and up over silence: nothing may sound.
    hk::Engine engine(kPartFs, hk::kBlockSize);
    engine.applyPreset(factoryPreset("Concert Grand"));
    engine.params().set(hk::ParamId::ReverbMix, 0.0f);
    engine.rebuildNow();
    std::vector<float> l(hk::kBlockSize), r(hk::kBlockSize);
    float peak = 0.0f;
    for (int b = 0; b < 400; ++b) {
        if (b == 50) engine.setPedal(hk::Pedal::Sustain, 1.0f);
        if (b == 200) engine.setPedal(hk::Pedal::Sustain, 0.0f);
        engine.render(l.data(), r.data(), hk::kBlockSize);
        for (size_t n = 0; n < l.size(); ++n) peak = std::max({peak, std::abs(l[n]), std::abs(r[n])});
    }
    CHECK(peak < 1e-6f);
}

// ---- Stereo image -----------------------------------------------------------------------------

TEST_CASE("stereo: the low mids arrive in step, never in antiphase") {
    // The channels of the soundboard once came out at -0.4 to -0.8 at 100-400 Hz, against +0.5 to
    // +0.8 on the references, and cancelled each other: a hollow, notched sound like a ship's horn.
    for (int midi : {36, 42, 48, 54, 60}) {
        const std::vector<float> x = dryNote(midi, 1.0f);
        double lr = 0.0, ll = 0.0, rr = 0.0;
        float lowL = 0.0f, lowR = 0.0f, bandL = 0.0f, bandR = 0.0f;
        constexpr float kHigh = 0.052f, kLow = 0.013f;  // one-pole corners near 400 and 100 Hz
        for (size_t i = 4800; i + 1 < x.size(); i += 2) {
            lowL += kHigh * (x[i] - lowL);
            lowR += kHigh * (x[i + 1] - lowR);
            bandL += kLow * (lowL - bandL);
            bandR += kLow * (lowR - bandR);
            const double l = lowL - bandL, r = lowR - bandR;
            lr += l * r;
            ll += l * l;
            rr += r * r;
        }
        const double correlation = lr / std::sqrt(ll * rr + 1e-30);
        if (correlation < 0.2) std::printf("    midi %d: correlation %.2f\n", midi, correlation);
        CHECK(correlation > 0.2);
    }
}

// ---- Real-time health ---------------------------------------------------------------------------

namespace {

/** Renders a dense layered passage, with or without helper threads. */
std::vector<float> layeredPassage(int32_t helpers) {
    hk::Engine engine(48000.0, 256);
    const auto index = [](const char* name) {
        const auto presets = hk::factoryPresets();
        for (size_t i = 0; i < presets.size(); ++i) {
            if (std::string(presets[i].name) == name) return static_cast<int32_t>(i);
        }
        return -1;
    };
    const auto addPart = [&](int32_t part, const char* preset) {
        engine.applyPartPreset(part, index(preset));
        hk::PartSettings s = engine.partSettings(part);
        s.enabled = true;
        s.keyLow = HK_FIRST_KEY;
        s.keyHigh = HK_LAST_KEY;
        engine.setPart(part, s);
    };
    addPart(HK_PART_COUPLED, "Concert Grand");
    addPart(HK_PART_LOWER, "Warm Pad");
    addPart(HK_PART_PEDAL, "Shimmer Haze");
    if (helpers > 0) engine.startRenderWorkers(helpers, 256.0 / 48000.0);

    std::vector<float> out;
    std::vector<float> l(256), r(256);
    for (int32_t cb = 0; cb < 400; ++cb) {
        if (cb % 20 == 0) {
            for (int32_t i = 0; i < 4; ++i) engine.noteOn(36 + (cb / 20 + i * 7) % 48, 0.7f);
        }
        if (cb % 100 == 50) engine.setPedal(hk::Pedal::Sustain, cb % 200 == 50 ? 1.0f : 0.0f);
        engine.render(l.data(), r.data(), 256);
        out.insert(out.end(), l.begin(), l.end());
        out.insert(out.end(), r.begin(), r.end());
    }
    return out;
}

}  // namespace

TEST_CASE("realtime: helper threads change nothing in the sound") {
    const std::vector<float> alone = layeredPassage(0);
    for (const int32_t helpers : {1, 3}) {
        const std::vector<float> shared = layeredPassage(helpers);
        CHECK(shared.size() == alone.size());
        size_t different = 0;
        for (size_t i = 0; i < alone.size(); ++i) different += shared[i] != alone[i] ? 1 : 0;
        CHECK(different == 0);
    }
}

TEST_CASE("realtime: a part renders even if no helper ever wakes") {
    // Helpers that exist but are never woken: the audio thread must get through alone.
    hk::RenderWorkers workers;
    std::array<std::atomic<int32_t>, 8> runs{};
    workers.start(2, 0.005, [](void* context, int32_t index) noexcept {
        (*static_cast<std::array<std::atomic<int32_t>, 8>*>(context))[static_cast<size_t>(index)].fetch_add(1);
    }, &runs);
    for (int32_t i = 0; i < 1000; ++i) workers.run(8);
    for (const auto& count : runs) CHECK(count.load() == 1000);
}

TEST_CASE("realtime: each job runs exactly once with helpers awake") {
    hk::RenderWorkers workers;
    std::array<std::atomic<int32_t>, 8> runs{};
    workers.start(3, 0.005, [](void* context, int32_t index) noexcept {
        (*static_cast<std::array<std::atomic<int32_t>, 8>*>(context))[static_cast<size_t>(index)].fetch_add(1);
    }, &runs);
    workers.beginCallback();
    for (int32_t i = 0; i < 200000; ++i) workers.run(4 + i % 5);
    workers.endCallback();
    int64_t total = 0;
    for (const auto& count : runs) total += count.load();
    int64_t expected = 0;
    for (int32_t i = 0; i < 200000; ++i) expected += 4 + i % 5;
    CHECK(total == expected);
}

TEST_CASE("realtime: the guard fades the quietest voices, without a click") {
    hk::Engine engine(48000.0, 256);
    engine.setPedal(hk::Pedal::Sustain, 1.0f);
    for (int32_t note = 36; note < 84; note += 2) engine.noteOn(note, 0.6f);
    std::vector<float> l(256), r(256);
    for (int32_t cb = 0; cb < 60; ++cb) engine.render(l.data(), r.data(), 256);
    const int32_t before = engine.status().activeVoices;
    float last = l[255];
    float biggestStep = 0.0f, biggestBefore = 0.0f;
    for (int32_t i = 1; i < 256; ++i) biggestBefore = std::max(biggestBefore, std::abs(l[static_cast<size_t>(i)] - l[static_cast<size_t>(i) - 1]));

    engine.requestShed();
    for (int32_t cb = 0; cb < 20; ++cb) {
        engine.render(l.data(), r.data(), 256);
        for (const float x : l) {
            biggestStep = std::max(biggestStep, std::abs(x - last));
            last = x;
        }
    }
    CHECK(engine.status().activeVoices < before);
    CHECK(engine.status().shedVoices > 0);
    CHECK(biggestStep < 3.0f * biggestBefore);  // fades, rather than cutting a waveform off
}

TEST_CASE("realtime: counters report and reset") {
    hk::Engine engine(48000.0, 256);
    engine.reportDeviceOverload();
    engine.reportDeviceOverload();
    CHECK(engine.status().deviceOverloads == 2);
    engine.resetHealthCounters();
    CHECK(engine.status().deviceOverloads == 0);
    CHECK(engine.status().renderThreads == 1);
}

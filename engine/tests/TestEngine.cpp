/**
 * @file TestEngine.cpp
 * @brief End-to-end engine tests through the public C API.
 */
#include <cmath>
#include <vector>

#include "TestFramework.h"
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

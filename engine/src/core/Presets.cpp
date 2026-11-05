/**
 * @file Presets.cpp
 * @brief Factory preset definitions.
 *
 * Presets are deliberately expressed as *differences* from the default
 * parameter set, so tuning the defaults (e.g. after calibration against
 * reference recordings) automatically benefits every preset.
 */
#include "core/Presets.h"

#include <array>

#include "core/Parameters.h"

namespace hk {
namespace {

constexpr std::array<PresetValue, 0> kConcert{};

constexpr std::array kIntimate = std::to_array<PresetValue>({
    {"hammer_hardness", 0.38f}, {"hammer_hardening", 0.4f}, {"soundboard_body", 0.9f},
    {"reverb_mix", 0.12f}, {"reverb_size", 0.25f}, {"reverb_decay", 1.2f}, {"tone", -2.0f},
});

constexpr std::array kBright = std::to_array<PresetValue>({
    {"hammer_hardness", 0.75f}, {"hammer_hardening", 0.7f}, {"soundboard_brightness", 0.4f},
    {"tone", 3.0f}, {"reverb_mix", 0.14f}, {"reverb_size", 0.35f}, {"stereo_width", 1.2f},
});

constexpr std::array kHall = std::to_array<PresetValue>({
    {"reverb_mix", 0.36f}, {"reverb_size", 0.9f}, {"reverb_decay", 3.6f},
    {"reverb_predelay", 28.0f}, {"reverb_damping", 0.55f}, {"stereo_width", 0.9f},
});

constexpr std::array kFelt = std::to_array<PresetValue>({
    {"hammer_hardness", 0.06f}, {"hammer_hardening", 0.15f}, {"hammer_mass", 1.5f},
    {"mechanical_noise", 0.65f}, {"hammer_knock", 0.55f}, {"damper_strength", 0.6f},
    {"soundboard_brightness", -0.5f}, {"tone", -5.0f}, {"reverb_mix", 0.16f},
    {"reverb_size", 0.3f},
});

constexpr std::array kHonkyTonk = std::to_array<PresetValue>({
    {"unison_detune", 11.0f}, {"hammer_hardness", 0.8f}, {"bridge_coupling", 1.4f},
    {"sustain", 0.7f}, {"stretch", 0.6f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.2f},
    {"tone", 2.0f},
});

constexpr std::array kUpright = std::to_array<PresetValue>({
    {"inharmonicity", 1.8f}, {"bridge_coupling", 1.6f}, {"sustain", 0.6f},
    {"strike_point", 1.15f}, {"soundboard_resonance", 0.7f}, {"soundboard_brightness", -0.3f},
    {"stereo_width", 0.5f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.2f}, {"reverb_decay", 0.9f},
});

constexpr std::array kAnechoic = std::to_array<PresetValue>({
    {"reverb_mix", 0.0f}, {"mechanical_noise", 0.0f}, {"hammer_knock", 0.0f},
});

constexpr std::array kPresets = std::to_array<Preset>({
    {"Concert Grand", "Nine-foot concert grand on stage, balanced and articulate.", kConcert},
    {"Intimate", "Softer voicing close-miked in a small room.", kIntimate},
    {"Bright Pop", "Hard, present voicing that cuts through a mix.", kBright},
    {"Concert Hall", "The concert grand in a large, reverberant hall.", kHall},
    {"Felt", "Muted felt piano: soft, breathy and close, with audible mechanics.", kFelt},
    {"Honky Tonk", "Detuned unisons and a short, bright sustain.", kHonkyTonk},
    {"Upright", "Shorter, stiffer strings and a boxy body.", kUpright},
    {"Anechoic", "Strings and soundboard only: no room, no mechanical noise.", kAnechoic},
});

}  // namespace

std::span<const Preset> factoryPresets() noexcept { return kPresets; }

bool applyPreset(ParameterStore& store, int32_t index) noexcept {
    if (index < 0 || index >= static_cast<int32_t>(kPresets.size())) return false;
    store.resetToDefaults();
    for (const PresetValue& v : kPresets[static_cast<size_t>(index)].values) {
        const int32_t p = findParam(v.paramId);
        if (p >= 0) store.set(static_cast<ParamId>(p), v.value);
    }
    return true;
}

}  // namespace hk

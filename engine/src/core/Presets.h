/**
 * @file Presets.h
 * @brief Factory presets: named sets of parameter overrides on top of the defaults.
 */
#pragma once

#include <cstdint>
#include <span>

namespace hk {

class ParameterStore;

/** One parameter override inside a preset, addressed by string id. */
struct PresetValue {
    const char* paramId;
    float value;
};

/** A factory preset. Parameters not listed keep their default value. */
struct Preset {
    const char* name;
    const char* category;     ///< Library category (presets of a category are contiguous).
    const char* description;
    const char* tags;         ///< Comma-separated search tags.
    int32_t instrument;       ///< hk_instrument selected by the preset.
    std::span<const PresetValue> values;
};

/** All factory presets, in display order. */
std::span<const Preset> factoryPresets() noexcept;

/** Resets `store` to defaults and applies preset `index`. Returns false if out of range. */
bool applyPreset(ParameterStore& store, int32_t index) noexcept;

}  // namespace hk

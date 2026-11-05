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

/** One extra part of a layered preset, built from another preset by name. */
struct PresetLayer {
    int32_t part;              ///< hk_part.
    const char* preset;
    float levelDb = 0.0f;
    float pan = 0.0f;
    int32_t transpose = 0;
    int32_t keyHigh = 0;       ///< Top MIDI note, or 0 for the part's role default.
};

/** A factory preset. Parameters not listed keep their default value. */
struct Preset {
    const char* name;
    const char* category;     ///< Library category (presets of a category are contiguous).
    const char* description;
    const char* tags;         ///< Comma-separated search tags.
    int32_t instrument;       ///< hk_instrument selected by the preset.
    std::span<const PresetValue> values;
    const char* base = nullptr;            ///< Preset to start from, then apply `values`.
    std::span<const PresetLayer> layers{}; ///< Extra parts of a layered patch.
};

/** All factory presets, in display order. */
std::span<const Preset> factoryPresets() noexcept;

/** Index of the preset called `name`, or -1. */
int32_t findPreset(const char* name) noexcept;

/** Resets `store` to defaults and applies preset `index`. Returns false if out of range. */
bool applyPreset(ParameterStore& store, int32_t index) noexcept;

}  // namespace hk

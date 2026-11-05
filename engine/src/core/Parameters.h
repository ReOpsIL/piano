/**
 * @file Parameters.h
 * @brief Static parameter table and the lock-free runtime parameter store.
 *
 * The table below is the single source of truth for every user-facing
 * parameter: its id, display metadata, range and how the engine reacts to a
 * change. The C API (`hk_param_*`), the factory presets and the SwiftUI front
 * end are all driven from it — add a parameter here and it shows up in the UI.
 */
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

namespace hk {

/** Stable parameter indices. The order defines the C API indices. */
enum class ParamId : int32_t {
    // Hammer
    HammerHardness,
    HammerHardening,
    HammerMass,
    StrikePoint,
    VelocityCurve,
    // Strings
    Inharmonicity,
    UnisonDetune,
    BridgeCoupling,
    Sustain,
    StringHfDamping,
    // Soundboard
    SoundboardResonance,
    SoundboardBrightness,
    SoundboardBody,
    Sympathetic,
    // Action
    DamperStrength,
    DamperTime,
    MechanicalNoise,
    HammerKnock,
    // Tuning
    TuningA4,
    Stretch,
    // Room
    ReverbMix,
    ReverbSize,
    ReverbDecay,
    ReverbDamping,
    ReverbPredelay,
    // Output
    StereoWidth,
    Tone,
    Volume,
    Polyphony,

    Count
};

inline constexpr int32_t kParamCount = static_cast<int32_t>(ParamId::Count);

/** What has to be recomputed when a parameter changes. */
enum class ParamScope : uint8_t {
    Live,       ///< Read by the audio thread every block (or at note-on). Instant.
    KeyModel,   ///< Requires rebuilding the per-key string/hammer model (worker thread).
    Soundboard  ///< Requires regenerating the soundboard impulse response (worker thread).
};

/** Static description of a parameter (mirrors hk_param_info + scope). */
struct ParamSpec {
    const char* id;
    const char* name;
    const char* group;
    const char* unit;
    const char* description;
    float minValue;
    float maxValue;
    float defaultValue;
    uint32_t flags;   ///< hk_param_flags bits.
    ParamScope scope;
};

/** Returns the spec of a parameter. */
const ParamSpec& paramSpec(ParamId id) noexcept;

/** Returns the full table (index == ParamId value). */
const std::array<ParamSpec, kParamCount>& paramTable() noexcept;

/** Looks up a parameter by its string id; returns -1 when unknown. */
int32_t findParam(const char* id) noexcept;

/**
 * Lock-free parameter storage shared between control threads and the audio
 * thread. Each value is an independent relaxed atomic float; additionally a
 * generation counter per rebuild scope lets the model builder detect changes
 * without polling every value.
 */
class ParameterStore {
public:
    ParameterStore() noexcept { resetToDefaults(); }

    /** Sets a value (clamped, integer-quantised if needed) and bumps the scope generation. */
    void set(ParamId id, float value) noexcept;

    /** Reads a value (relaxed; safe from any thread). */
    float get(ParamId id) const noexcept {
        return values_[static_cast<size_t>(id)].load(std::memory_order_relaxed);
    }

    /** Restores every parameter to its default value. */
    void resetToDefaults() noexcept;

    /** Monotonic counter incremented whenever a parameter of `scope` changes. */
    uint32_t generation(ParamScope scope) const noexcept {
        return generations_[static_cast<size_t>(scope)].load(std::memory_order_acquire);
    }

private:
    std::array<std::atomic<float>, kParamCount> values_{};
    std::array<std::atomic<uint32_t>, 3> generations_{};
};

}  // namespace hk

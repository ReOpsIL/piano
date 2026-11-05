/**
 * @file Parameters.cpp
 * @brief The parameter table (ranges, defaults, tooltips) and ParameterStore.
 */
#include "core/Parameters.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "hk_engine.h"

namespace hk {
namespace {

constexpr uint32_t kLog = HK_PARAM_FLAG_LOG;
constexpr uint32_t kInt = HK_PARAM_FLAG_INTEGER;
constexpr uint32_t kRebuild = HK_PARAM_FLAG_REBUILD;
constexpr uint32_t kBipolar = HK_PARAM_FLAG_BIPOLAR;

using S = ParamScope;

// clang-format off
constexpr std::array<ParamSpec, kParamCount> kTable = {{
    // ---- Hammer ---------------------------------------------------------------------------
    {"hammer_hardness", "Hardness", "Hammer", "",
     "Stiffness of the hammer felt. Harder felt gives a shorter contact and a brighter tone.",
     0.0f, 1.0f, 0.5f, 0, S::Live},
    {"hammer_hardening", "Hardening", "Hammer", "",
     "How much the felt stiffens as you play louder (felt is strongly non-linear).",
     0.0f, 1.0f, 0.5f, 0, S::Live},
    {"hammer_mass", "Mass", "Hammer", "x",
     "Hammer mass relative to a concert grand. Heavier hammers stay longer on the string: rounder, darker.",
     0.5f, 2.0f, 1.0f, kLog, S::Live},
    {"strike_point", "Strike Point", "Hammer", "x",
     "Where the hammer hits along the string, relative to the standard 1/8 ratio. Shapes which partials are excited.",
     0.6f, 1.6f, 1.0f, kRebuild, S::KeyModel},
    {"velocity_curve", "Velocity Curve", "Hammer", "",
     "Response curve from key velocity to hammer speed. Below 1 is more sensitive, above 1 needs harder playing.",
     0.4f, 2.5f, 1.0f, kLog, S::Live},

    // ---- Strings --------------------------------------------------------------------------
    {"inharmonicity", "Inharmonicity", "Strings", "x",
     "String stiffness. Stretches the upper partials sharp, the signature of a real piano string.",
     0.0f, 2.5f, 1.0f, kRebuild, S::KeyModel},
    {"unison_detune", "Unison Width", "Strings", "ct",
     "Detuning between the 2-3 strings of a note. Small values give a living chorus, large values a honky-tonk.",
     0.0f, 20.0f, 0.5f, kRebuild, S::KeyModel},
    {"bridge_coupling", "Coupling", "Strings", "x",
     "How strongly the strings drive the bridge: more coupling means a louder, faster-decaying prompt sound.",
     0.25f, 4.0f, 1.0f, kLog | kRebuild, S::KeyModel},
    {"sustain", "Sustain", "Strings", "x",
     "Scales the internal losses of the strings: the length of the aftersound.",
     0.25f, 4.0f, 1.0f, kLog | kRebuild, S::KeyModel},
    {"string_hf_damping", "HF Damping", "Strings", "x",
     "Frequency-dependent string losses. Higher values make upper partials die away faster.",
     0.25f, 4.0f, 1.0f, kLog | kRebuild, S::KeyModel},

    // ---- Soundboard -----------------------------------------------------------------------
    {"soundboard_resonance", "Resonance", "Soundboard", "",
     "Ring time of the soundboard modes (lower internal damping of the spruce board).",
     0.0f, 1.0f, 0.5f, kRebuild, S::Soundboard},
    {"soundboard_brightness", "Brightness", "Soundboard", "",
     "Radiation balance of the soundboard between warm low modes and airy high modes.",
     -1.0f, 1.0f, 0.0f, kRebuild | kBipolar, S::Soundboard},
    {"soundboard_body", "Body", "Soundboard", "",
     "Amount of sound radiated through the soundboard versus the direct string sound.",
     0.0f, 1.0f, 0.85f, 0, S::Live},
    {"sympathetic", "Sympathetic", "Soundboard", "",
     "Sympathetic resonance of undamped strings (most audible with the sustain pedal down).",
     0.0f, 1.0f, 0.5f, 0, S::Live},

    // ---- Action ---------------------------------------------------------------------------
    {"damper_strength", "Dampers", "Action", "x",
     "Efficiency of the damper felts when a key is released.",
     0.25f, 3.0f, 1.0f, kLog, S::Live},
    {"damper_time", "Damper Time", "Action", "ms",
     "How long the damper takes to settle onto the strings after release.",
     5.0f, 200.0f, 35.0f, kLog, S::Live},
    {"mechanical_noise", "Mechanics", "Action", "",
     "Key release, damper and pedal noises of the action.",
     0.0f, 1.0f, 0.3f, 0, S::Live},
    {"hammer_knock", "Knock", "Action", "",
     "Hammer and key-bed knock transmitted to the soundboard at each strike.",
     0.0f, 1.0f, 0.35f, 0, S::Live},

    // ---- Tuning ---------------------------------------------------------------------------
    {"tuning_a4", "A4", "Tuning", "Hz",
     "Concert pitch of A4.",
     415.0f, 466.0f, 440.0f, kRebuild, S::KeyModel},
    {"stretch", "Stretch", "Tuning", "x",
     "Octave stretching applied by piano tuners to compensate for inharmonicity (1 = typical concert tuning).",
     0.0f, 2.0f, 1.0f, kRebuild, S::KeyModel},

    // ---- Room -----------------------------------------------------------------------------
    {"reverb_mix", "Mix", "Room", "",
     "Level of the room reverberation.",
     0.0f, 1.0f, 0.2f, 0, S::Live},
    {"reverb_size", "Size", "Room", "",
     "Room dimensions, from a small studio to a concert hall.",
     0.0f, 1.0f, 0.5f, 0, S::Live},
    {"reverb_decay", "Decay", "Room", "s",
     "Reverberation time (RT60) of the room.",
     0.3f, 10.0f, 2.2f, kLog, S::Live},
    {"reverb_damping", "Damping", "Room", "",
     "High-frequency absorption of the room surfaces.",
     0.0f, 1.0f, 0.5f, 0, S::Live},
    {"reverb_predelay", "Pre-delay", "Room", "ms",
     "Delay before the first reflections arrive.",
     0.0f, 80.0f, 12.0f, 0, S::Live},

    // ---- Output ---------------------------------------------------------------------------
    {"stereo_width", "Width", "Output", "",
     "Stereo spread of the keyboard (bass left, treble right as heard from the bench).",
     0.0f, 1.5f, 1.0f, 0, S::Live},
    {"tone", "Tone", "Output", "dB",
     "Tilt equaliser: negative is darker, positive is brighter.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live},
    {"volume", "Volume", "Output", "dB",
     "Master output level.",
     -40.0f, 6.0f, 0.0f, 0, S::Live},
    {"polyphony", "Polyphony", "Output", "",
     "Maximum number of simultaneously vibrating keys (the quietest are released first).",
     8.0f, 88.0f, 64.0f, kInt, S::Live},
}};
// clang-format on

}  // namespace

const ParamSpec& paramSpec(ParamId id) noexcept { return kTable[static_cast<size_t>(id)]; }

const std::array<ParamSpec, kParamCount>& paramTable() noexcept { return kTable; }

int32_t findParam(const char* id) noexcept {
    if (id == nullptr) return -1;
    for (int32_t i = 0; i < kParamCount; ++i) {
        if (std::strcmp(kTable[static_cast<size_t>(i)].id, id) == 0) return i;
    }
    return -1;
}

void ParameterStore::set(ParamId id, float value) noexcept {
    const ParamSpec& spec = paramSpec(id);
    if (!std::isfinite(value)) return;
    value = std::clamp(value, spec.minValue, spec.maxValue);
    if (spec.flags & HK_PARAM_FLAG_INTEGER) value = std::round(value);

    auto& slot = values_[static_cast<size_t>(id)];
    if (slot.load(std::memory_order_relaxed) == value) return;
    slot.store(value, std::memory_order_relaxed);
    generations_[static_cast<size_t>(spec.scope)].fetch_add(1, std::memory_order_acq_rel);
}

void ParameterStore::resetToDefaults() noexcept {
    for (int32_t i = 0; i < kParamCount; ++i) {
        set(static_cast<ParamId>(i), kTable[static_cast<size_t>(i)].defaultValue);
    }
    // Make sure a reset always triggers a rebuild check even if values were equal.
    for (auto& g : generations_) g.fetch_add(1, std::memory_order_acq_rel);
}

}  // namespace hk

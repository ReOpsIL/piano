/**
 * @file Presets.cpp
 * @brief The factory preset library.
 *
 * Presets are expressed as *differences* from the default parameter set, so
 * re-calibrating the defaults benefits every preset. Each preset sets the
 * "instrument" parameter implicitly (from Preset::instrument), so lists only
 * contain the sound-design overrides.
 *
 * Categories (contiguous, in display order):
 *   Grand Pianos, Uprights & Vintage, Felt & Creative, Early Keyboards,
 *   Electric Pianos, Tonewheel Organs, Combo & Pipe Organs, Synthesizers, Poly Synths,
 *   Bass & Leads, Particles, Layers & Splits, Studio Tools.
 *
 * A layered preset names a base preset for Main and other presets for its extra parts, so it
 * keeps up with any recalibration of those sounds.
 *
 * Organ registrations are written as the conventional nine-digit drawbar
 * string (16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1') via the `bars()` helper.
 */
#include "core/Presets.h"

#include <array>
#include <cstring>

#include "core/Parameters.h"
#include "hk_engine.h"

namespace hk {
namespace {

using V = PresetValue;
constexpr int32_t kAcoustic = HK_INSTRUMENT_ACOUSTIC;
constexpr int32_t kElectric = HK_INSTRUMENT_ELECTRIC;
constexpr int32_t kOrgan = HK_INSTRUMENT_ORGAN;
constexpr int32_t kSynth = HK_INSTRUMENT_SYNTH;
constexpr int32_t kParticles = HK_INSTRUMENT_PARTICLES;

/** Expands a 9-digit drawbar registration ("888000000") into parameter values (prefix of a preset). */
constexpr std::array<PresetValue, 9> bars(const char (&r)[10]) {
    return {{{"drawbar_16", float(r[0] - '0')}, {"drawbar_5_1_3", float(r[1] - '0')},
             {"drawbar_8", float(r[2] - '0')}, {"drawbar_4", float(r[3] - '0')},
             {"drawbar_2_2_3", float(r[4] - '0')}, {"drawbar_2", float(r[5] - '0')},
             {"drawbar_1_3_5", float(r[6] - '0')}, {"drawbar_1_1_3", float(r[7] - '0')},
             {"drawbar_1", float(r[8] - '0')}}};
}

/** Concatenates a drawbar registration with further overrides. */
template <size_t N>
constexpr std::array<PresetValue, 9 + N> organ(const char (&registration)[10], const std::array<PresetValue, N>& rest) {
    std::array<PresetValue, 9 + N> out{};
    const auto b = bars(registration);
    for (size_t i = 0; i < 9; ++i) out[i] = b[i];
    for (size_t i = 0; i < N; ++i) out[9 + i] = rest[i];
    return out;
}

// clang-format off
// ---- Grand Pianos -----------------------------------------------------------------------------
constexpr std::array<V, 0> kConcert{};
constexpr std::array kConcertBright = std::to_array<V>({{"hammer_hardness", 0.68f}, {"hammer_hardening", 0.65f}, {"soundboard_brightness", 0.3f}, {"tone", 2.0f}, {"volume", 1.5f}});
constexpr std::array kConcertWarm = std::to_array<V>({{"hammer_hardness", 0.35f}, {"hammer_hardening", 0.4f}, {"soundboard_brightness", -0.35f}, {"tone", -2.0f}, {"reverb_mix", 0.24f}, {"volume", -2.0f}});
constexpr std::array kHall = std::to_array<V>({{"reverb_mix", 0.36f}, {"reverb_size", 0.9f}, {"reverb_decay", 3.6f}, {"reverb_predelay", 28.0f}, {"reverb_damping", 0.55f}, {"stereo_width", 0.9f}});
constexpr std::array kStudio = std::to_array<V>({{"reverb_mix", 0.1f}, {"reverb_size", 0.3f}, {"reverb_decay", 1.1f}, {"stereo_width", 1.25f}, {"soundboard_body", 0.75f}, {"tone", 1.0f}});
constexpr std::array kIntimate = std::to_array<V>({{"hammer_hardness", 0.38f}, {"hammer_hardening", 0.4f}, {"soundboard_body", 0.9f}, {"reverb_mix", 0.12f}, {"reverb_size", 0.25f}, {"reverb_decay", 1.2f}, {"tone", -2.0f}});
constexpr std::array kJazzClub = std::to_array<V>({{"hammer_hardness", 0.45f}, {"sympathetic", 0.6f}, {"reverb_mix", 0.18f}, {"reverb_size", 0.35f}, {"reverb_decay", 1.3f}, {"tone", -1.0f}, {"stereo_width", 0.9f}});
constexpr std::array kChamber = std::to_array<V>({{"piano_size", 1.9f}, {"reverb_mix", 0.2f}, {"reverb_size", 0.45f}, {"volume", 5.5f}});
constexpr std::array kBaby = std::to_array<V>({{"piano_size", 1.55f}, {"reverb_mix", 0.16f}, {"reverb_size", 0.35f}, {"stereo_width", 0.85f}, {"volume", 3.5f}});
constexpr std::array kBallad = std::to_array<V>({{"hammer_hardness", 0.6f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}, {"reverb_decay", 2.8f}, {"stereo_width", 1.3f}, {"tone", 1.5f}});
constexpr std::array kBright = std::to_array<V>({{"hammer_hardness", 0.75f}, {"hammer_hardening", 0.7f}, {"soundboard_brightness", 0.4f}, {"tone", 3.0f}, {"reverb_mix", 0.14f}, {"reverb_size", 0.35f}, {"stereo_width", 1.2f}, {"volume", 1.5f}});
constexpr std::array kRock = std::to_array<V>({{"hammer_hardness", 0.85f}, {"hammer_hardening", 0.8f}, {"soundboard_brightness", 0.5f}, {"soundboard_body", 0.7f}, {"tone", 4.0f}, {"reverb_mix", 0.1f}, {"stereo_width", 1.1f}, {"volume", 5.5f}});
constexpr std::array kCinematic = std::to_array<V>({{"hammer_hardness", 0.4f}, {"reverb_mix", 0.5f}, {"reverb_size", 1.0f}, {"reverb_decay", 6.0f}, {"reverb_predelay", 40.0f}, {"tone", -1.0f}, {"sympathetic", 0.7f}});

// ---- Uprights & Vintage ---------------------------------------------------------------------
constexpr std::array kStudioUpright = std::to_array<V>({{"case_level", 0.36f}, {"case_ring", 0.8f}, {"board_fullness", 0.4f}, {"piano_size", 1.32f}, {"strike_point", 1.1f}, {"soundboard_resonance", 0.65f}, {"reverb_mix", 0.12f}, {"reverb_size", 0.25f}, {"reverb_decay", 0.9f}, {"stereo_width", 0.6f}, {"volume", 2.0f}});
constexpr std::array kParlour = std::to_array<V>({{"case_level", 0.36f}, {"case_ring", 0.6f}, {"case_wood", -0.3f}, {"board_fullness", 0.35f}, {"piano_size", 1.25f}, {"inharmonicity", 1.3f}, {"bridge_coupling", 1.6f}, {"sustain", 0.6f}, {"strike_point", 1.15f}, {"soundboard_resonance", 0.7f}, {"soundboard_brightness", -0.3f}, {"stereo_width", 0.5f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.2f}, {"reverb_decay", 0.9f}, {"volume", 12.5f}});
constexpr std::array kOldUpright = std::to_array<V>({{"case_level", 0.34f}, {"case_ring", 0.5f}, {"case_wood", -0.5f}, {"board_fullness", 0.35f}, {"piano_size", 1.3f}, {"unison_detune", 3.0f}, {"stretch", 0.5f}, {"sustain", 0.7f}, {"hammer_hardness", 0.7f}, {"soundboard_brightness", -0.2f}, {"tone", -1.0f}, {"mechanical_noise", 0.55f}, {"stereo_width", 0.5f}, {"volume", 6.0f}});
constexpr std::array kHonkyTonk = std::to_array<V>({{"case_level", 0.3f}, {"case_ring", 0.7f}, {"case_wood", 0.4f}, {"board_fullness", 0.35f}, {"piano_size", 1.35f}, {"unison_detune", 11.0f}, {"hammer_hardness", 0.8f}, {"bridge_coupling", 1.4f}, {"sustain", 0.7f}, {"stretch", 0.6f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.2f}, {"tone", 2.0f}, {"volume", 3.5f}});
constexpr std::array kSaloon = std::to_array<V>({{"case_level", 0.34f}, {"case_ring", 0.7f}, {"case_wood", 0.3f}, {"board_fullness", 0.35f}, {"piano_size", 1.35f}, {"unison_detune", 6.0f}, {"hammer_hardness", 0.82f}, {"mechanical_noise", 0.6f}, {"hammer_knock", 0.55f}, {"reverb_mix", 0.15f}, {"reverb_size", 0.3f}, {"tone", 1.0f}, {"volume", 2.5f}});
constexpr std::array kPractice = std::to_array<V>({{"case_level", 0.28f}, {"case_ring", 0.6f}, {"case_wood", -0.4f}, {"board_fullness", 0.4f}, {"piano_size", 1.25f}, {"hammer_hardness", 0.18f}, {"hammer_mass", 1.4f}, {"tone", -4.0f}, {"mechanical_noise", 0.5f}, {"reverb_mix", 0.06f}, {"reverb_size", 0.15f}, {"volume", 11}});

// ---- Felt & Creative --------------------------------------------------------------------------
constexpr std::array kFelt = std::to_array<V>({{"case_wood", -0.4f}, {"board_fullness", 0.65f}, {"hammer_hardness", 0.06f}, {"hammer_hardening", 0.15f}, {"hammer_mass", 1.5f}, {"mechanical_noise", 0.65f}, {"hammer_knock", 0.55f}, {"damper_strength", 0.6f}, {"soundboard_brightness", -0.5f}, {"tone", -5.0f}, {"reverb_mix", 0.16f}, {"reverb_size", 0.3f}, {"volume", -2.0f}});
constexpr std::array kAmbientFelt = std::to_array<V>({{"case_wood", -0.4f}, {"board_fullness", 0.65f}, {"hammer_hardness", 0.08f}, {"hammer_hardening", 0.15f}, {"hammer_mass", 1.5f}, {"mechanical_noise", 0.45f}, {"soundboard_brightness", -0.4f}, {"tone", -4.0f}, {"sympathetic", 0.8f}, {"reverb_mix", 0.55f}, {"reverb_size", 1.0f}, {"reverb_decay", 7.0f}, {"reverb_predelay", 30.0f}, {"volume", -1.5f}});
constexpr std::array kLullaby = std::to_array<V>({{"hammer_hardness", 0.15f}, {"hammer_hardening", 0.3f}, {"sympathetic", 0.8f}, {"tone", -3.0f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.55f}, {"reverb_decay", 2.5f}});
constexpr std::array kDreamHall = std::to_array<V>({{"sympathetic", 1.0f}, {"sustain", 1.6f}, {"reverb_mix", 0.45f}, {"reverb_size", 0.95f}, {"reverb_decay", 5.0f}, {"stereo_width", 1.4f}});
constexpr std::array kBellGrand = std::to_array<V>({{"inharmonicity", 2.5f}, {"strike_point", 0.65f}, {"hammer_hardness", 0.9f}, {"sustain", 1.4f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}});
constexpr std::array kPureStrings = std::to_array<V>({{"inharmonicity", 0.0f}, {"unison_detune", 0.0f}, {"stretch", 0.0f}, {"sustain", 2.0f}, {"reverb_mix", 0.25f}});
constexpr std::array kWideOpen = std::to_array<V>({{"stereo_width", 1.5f}, {"sympathetic", 0.75f}, {"reverb_mix", 0.28f}, {"reverb_size", 0.75f}, {"reverb_decay", 3.0f}, {"tone", 1.0f}});

// ---- Early Keyboards ----------------------------------------------------------------------------
constexpr std::array kFortepiano = std::to_array<V>({{"case_ring", 0.6f}, {"case_wood", 0.3f}, {"board_fullness", 0.3f}, {"piano_size", 2.2f}, {"hammer_mass", 0.55f}, {"hammer_hardness", 0.8f}, {"hammer_hardening", 0.3f}, {"bridge_coupling", 1.6f}, {"sustain", 0.55f}, {"unison_detune", 1.0f}, {"soundboard_resonance", 0.3f}, {"stretch", 0.3f}, {"tuning_a4", 430.0f}, {"damper_strength", 1.6f}, {"reverb_mix", 0.2f}, {"reverb_size", 0.45f}, {"volume", 5.0f}});
constexpr std::array kHarpsichord = std::to_array<V>({{"case_level", 0.2f}, {"case_ring", 0.5f}, {"case_wood", 0.7f}, {"board_fullness", 0.2f}, {"single_strings_top", 20}, {"double_strings_top", 108}, {"excitation", 1.0f}, {"piano_size", 2.3f}, {"unison_detune", 1.2f}, {"inharmonicity", 0.4f}, {"sustain", 0.8f}, {"string_hf_damping", 0.6f}, {"soundboard_resonance", 0.65f}, {"soundboard_brightness", 0.4f}, {"tuning_a4", 415.0f}, {"stretch", 0.0f}, {"damper_strength", 1.4f}, {"sympathetic", 0.3f}, {"reverb_mix", 0.2f}, {"reverb_size", 0.45f}});
constexpr std::array kHarpsichordSingle = std::to_array<V>({{"case_level", 0.2f}, {"case_ring", 0.5f}, {"case_wood", 0.7f}, {"board_fullness", 0.2f}, {"single_strings_top", 108}, {"excitation", 1.0f}, {"piano_size", 2.3f}, {"inharmonicity", 0.4f}, {"sustain", 0.8f}, {"string_hf_damping", 0.6f}, {"soundboard_resonance", 0.65f}, {"soundboard_brightness", 0.4f}, {"tuning_a4", 415.0f}, {"stretch", 0.0f}, {"damper_strength", 1.4f}, {"sympathetic", 0.3f}, {"reverb_mix", 0.2f}, {"reverb_size", 0.45f}, {"volume", -1.0f}});
constexpr std::array kHarpsichord84 = std::to_array<V>({{"case_level", 0.2f}, {"case_ring", 0.5f}, {"case_wood", 0.7f}, {"board_fullness", 0.2f}, {"single_strings_top", 20}, {"double_strings_top", 108}, {"excitation", 1.0f}, {"octave_choir", 0.7f}, {"piano_size", 2.3f}, {"unison_detune", 1.2f}, {"inharmonicity", 0.4f}, {"sustain", 0.8f}, {"string_hf_damping", 0.6f}, {"soundboard_resonance", 0.65f}, {"soundboard_brightness", 0.4f}, {"tuning_a4", 415.0f}, {"stretch", 0.0f}, {"damper_strength", 1.4f}, {"sympathetic", 0.3f}, {"reverb_mix", 0.22f}, {"reverb_size", 0.5f}, {"volume", -3.0f}});
constexpr std::array kLute = std::to_array<V>({{"case_level", 0.24f}, {"case_ring", 0.5f}, {"case_wood", 0.2f}, {"board_fullness", 0.3f}, {"excitation", 1.0f}, {"piano_size", 2.3f}, {"unison_detune", 0.6f}, {"inharmonicity", 0.4f}, {"sustain", 0.4f}, {"string_hf_damping", 3.5f}, {"hammer_hardness", 0.35f}, {"soundboard_resonance", 0.6f}, {"tuning_a4", 415.0f}, {"stretch", 0.0f}, {"reverb_mix", 0.18f}, {"reverb_size", 0.35f}});

// ---- Electric Pianos ------------------------------------------------------------------------------
constexpr std::array<V, 0> kTineStage{};
constexpr std::array kTineSuitcase = std::to_array<V>({{"ep_tremolo_depth", 0.6f}, {"ep_tremolo_rate", 4.8f}, {"ep_drive", 0.1f}, {"ep_bass", 2.0f}, {"reverb_mix", 0.15f}});
constexpr std::array kTineBell = std::to_array<V>({{"ep_bell", 0.9f}, {"ep_hardness", 0.8f}, {"ep_pickup_symmetry", 0.25f}, {"ep_treble", 4.0f}, {"reverb_mix", 0.22f}});
constexpr std::array kTineMellow = std::to_array<V>({{"ep_bell", 0.2f}, {"ep_hardness", 0.3f}, {"ep_treble", -4.0f}, {"ep_pickup_symmetry", 0.6f}, {"ep_pickup_proximity", 0.3f}, {"reverb_mix", 0.18f}});
constexpr std::array kTineBark = std::to_array<V>({{"ep_pickup_proximity", 0.9f}, {"ep_pickup_symmetry", 0.8f}, {"ep_drive", 0.35f}, {"ep_hardness", 0.7f}, {"ep_bass", 1.0f}, {"reverb_mix", 0.1f}});
constexpr std::array kTine80s = std::to_array<V>({{"ep_bell", 1.0f}, {"ep_hardness", 0.9f}, {"ep_pickup_symmetry", 0.2f}, {"ep_treble", 6.0f}, {"ep_bass", -2.0f}, {"ep_tremolo_depth", 0.18f}, {"ep_tremolo_rate", 6.5f}, {"reverb_mix", 0.28f}, {"reverb_size", 0.6f}});
// Classic tine-piano sounds of records: effects chains as much as the instrument.
constexpr std::array kTinePhase = std::to_array<V>({{"fx_phaser", 0.75f}, {"fx_phaser_rate", 0.45f}, {"ep_drive", 0.15f}, {"ep_bell", 0.55f}, {"reverb_mix", 0.16f}});
constexpr std::array kTineFunkPhase = std::to_array<V>({{"fx_phaser", 0.6f}, {"fx_phaser_rate", 1.3f}, {"ep_pickup_proximity", 0.8f}, {"ep_pickup_symmetry", 0.75f}, {"ep_drive", 0.3f}, {"ep_hardness", 0.7f}, {"reverb_mix", 0.08f}});
constexpr std::array kTineChorusBallad = std::to_array<V>({{"fx_chorus", 0.65f}, {"fx_chorus_rate", 0.5f}, {"ep_bell", 0.75f}, {"ep_hardness", 0.65f}, {"ep_treble", 2.0f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.65f}});
constexpr std::array kTineNeoSoul = std::to_array<V>({{"ep_bell", 0.3f}, {"ep_hardness", 0.4f}, {"ep_pickup_symmetry", 0.6f}, {"ep_bass", 2.5f}, {"ep_treble", -2.5f}, {"fx_chorus", 0.35f}, {"fx_chorus_rate", 0.35f}, {"ep_tremolo_depth", 0.25f}, {"ep_tremolo_rate", 3.2f}, {"reverb_mix", 0.2f}});
constexpr std::array kTineRotary = std::to_array<V>({{"fx_rotary", 1.0f}, {"rotary_speed", 0.0f}, {"ep_drive", 0.3f}, {"ep_pickup_proximity", 0.6f}, {"reverb_mix", 0.14f}});
constexpr std::array kTineSpaceEcho = std::to_array<V>({{"fx_delay", 0.35f}, {"fx_delay_time", 420.0f}, {"fx_delay_feedback", 0.45f}, {"fx_chorus", 0.3f}, {"ep_bell", 0.6f}, {"reverb_mix", 0.28f}, {"reverb_size", 0.7f}});
constexpr std::array kTineLoFi = std::to_array<V>({{"ep_treble", -8.0f}, {"ep_bass", 1.5f}, {"ep_drive", 0.3f}, {"ep_decay", 0.7f}, {"fx_chorus", 0.4f}, {"fx_chorus_rate", 2.2f}, {"ep_tremolo_depth", 0.15f}, {"ep_tremolo_rate", 5.5f}, {"reverb_mix", 0.18f}, {"reverb_size", 0.3f}});
constexpr std::array kTineDreamy = std::to_array<V>({{"ep_bell", 0.85f}, {"fx_chorus", 0.5f}, {"fx_delay", 0.3f}, {"fx_delay_time", 520.0f}, {"fx_delay_feedback", 0.5f}, {"ep_tremolo_depth", 0.3f}, {"ep_tremolo_rate", 2.0f}, {"reverb_mix", 0.5f}, {"reverb_size", 0.95f}, {"reverb_decay", 4.5f}});
constexpr std::array kTineFastSuitcase = std::to_array<V>({{"ep_tremolo_depth", 0.85f}, {"ep_tremolo_rate", 7.0f}, {"ep_drive", 0.12f}, {"reverb_mix", 0.12f}});
constexpr std::array kTineClean = std::to_array<V>({{"ep_drive", 0.0f}, {"reverb_mix", 0.0f}, {"ep_pickup_symmetry", 0.45f}, {"stereo_width", 0.0f}});
constexpr std::array kTineJazz = std::to_array<V>({{"ep_bell", 0.25f}, {"ep_hardness", 0.35f}, {"ep_treble", -3.0f}, {"fx_chorus", 0.2f}, {"reverb_mix", 0.25f}, {"reverb_size", 0.4f}});
constexpr std::array kTineGospel = std::to_array<V>({{"ep_drive", 0.5f}, {"ep_pickup_proximity", 0.85f}, {"ep_pickup_symmetry", 0.8f}, {"fx_rotary", 0.7f}, {"rotary_speed", 1.0f}, {"reverb_mix", 0.15f}});
constexpr std::array kReedPhaser = std::to_array<V>({{"ep_type", 1.0f}, {"fx_phaser", 0.55f}, {"fx_phaser_rate", 0.7f}, {"ep_drive", 0.2f}, {"reverb_mix", 0.12f}, {"volume", 3.5f}});
constexpr std::array kReedRotary = std::to_array<V>({{"ep_type", 1.0f}, {"fx_rotary", 1.0f}, {"rotary_speed", 1.0f}, {"ep_drive", 0.35f}, {"reverb_mix", 0.12f}, {"volume", 2.0f}});

constexpr std::array kReedClassic = std::to_array<V>({{"ep_type", 1.0f}, {"ep_pickup_proximity", 0.5f}, {"reverb_mix", 0.14f}, {"volume", 2.0f}});
constexpr std::array kReedGrowl = std::to_array<V>({{"ep_type", 1.0f}, {"ep_pickup_proximity", 0.9f}, {"ep_drive", 0.4f}, {"ep_hardness", 0.7f}, {"reverb_mix", 0.1f}});
constexpr std::array kReedTremolo = std::to_array<V>({{"ep_type", 1.0f}, {"ep_tremolo_depth", 0.55f}, {"ep_tremolo_rate", 5.5f}, {"ep_tremolo_stereo", 0.0f}, {"reverb_mix", 0.16f}, {"volume", 4.5f}});
constexpr std::array kElectricGrand = std::to_array<V>({{"piano_size", 1.75f}, {"soundboard_body", 0.08f}, {"sustain", 0.7f}, {"hammer_hardness", 0.75f}, {"unison_detune", 2.5f}, {"sympathetic", 0.2f}, {"tone", 3.0f}, {"reverb_mix", 0.12f}, {"stereo_width", 0.7f}, {"volume", 10.0f}});

// ---- Tonewheel Organs -----------------------------------------------------------------------------
constexpr auto kOrganFull = organ("888888888", std::to_array<V>({{"rotary_speed", 1.0f}, {"organ_drive", 0.3f}, {"vibrato_mode", 6.0f}, {"volume", -3.5f}}));
constexpr auto kOrganJazz = organ("888000000", std::to_array<V>({{"perc_on", 1.0f}, {"perc_harmonic", 1.0f}, {"perc_decay", 0.0f}, {"vibrato_mode", 6.0f}, {"key_click", 0.6f}}));
constexpr auto kOrganGospel = organ("888800008", std::to_array<V>({{"vibrato_mode", 6.0f}, {"rotary_speed", 1.0f}, {"organ_drive", 0.2f}, {"volume", -3.0f}}));
constexpr auto kOrganRock = organ("888000000", std::to_array<V>({{"organ_drive", 0.75f}, {"rotary_speed", 1.0f}, {"key_click", 0.7f}, {"rotary_mic_distance", 0.25f}}));
constexpr auto kOrganBlues = organ("888800000", std::to_array<V>({{"perc_on", 1.0f}, {"perc_harmonic", 0.0f}, {"vibrato_mode", 6.0f}, {"organ_drive", 0.25f}, {"volume", -3.0f}}));
constexpr auto kOrganBallad = organ("008800000", std::to_array<V>({{"vibrato_mode", 5.0f}, {"key_click", 0.2f}, {"organ_tone", 0.45f}, {"reverb_mix", 0.25f}, {"volume", 1.5f}}));
constexpr auto kOrganSoul = organ("888600000", std::to_array<V>({{"vibrato_mode", 6.0f}, {"rotary_speed", 1.0f}, {"organ_drive", 0.35f}, {"volume", -3.0f}}));
constexpr auto kOrganReggae = organ("008000000", std::to_array<V>({{"perc_on", 1.0f}, {"perc_harmonic", 1.0f}, {"perc_decay", 0.0f}, {"rotary_mix", 0.0f}, {"key_click", 0.3f}, {"volume", 0.8f}}));
constexpr auto kOrganFlute = organ("008000000", std::to_array<V>({{"key_click", 0.25f}, {"leakage", 0.15f}, {"rotary_speed", 0.0f}, {"reverb_mix", 0.22f}, {"volume", 3.5f}}));
constexpr auto kOrganPad = organ("838000000", std::to_array<V>({{"vibrato_mode", 3.0f}, {"key_click", 0.1f}, {"organ_tone", 0.4f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}}));
constexpr auto kOrganWhistle = organ("800000008", std::to_array<V>({{"rotary_speed", 1.0f}, {"key_click", 0.5f}, {"volume", 1.5f}}));
constexpr auto kOrganModern = organ("888500000", std::to_array<V>({{"leakage", 0.05f}, {"key_click", 0.3f}, {"perc_on", 1.0f}, {"perc_volume", 1.0f}, {"vibrato_mode", 6.0f}, {"organ_drive", 0.15f}}));
constexpr auto kOrganChurch = organ("868868868", std::to_array<V>({{"rotary_mix", 0.0f}, {"vibrato_mode", 2.0f}, {"key_click", 0.15f}, {"reverb_mix", 0.45f}, {"reverb_size", 1.0f}, {"reverb_decay", 4.5f}, {"volume", -5.0f}}));

// ---- Combo & Pipe Organs ------------------------------------------------------------------------------

constexpr auto kComboBright = organ("808080800", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 2}, {"organ_tone", 0.8f}, {"reverb_mix", 0.15f}}));
constexpr auto kComboSoft = organ("008800000", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 1}, {"organ_tone", 0.45f}, {"reverb_mix", 0.2f}}));
constexpr auto kComboGarage = organ("888800000", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"organ_drive", 0.35f}, {"organ_tone", 0.7f}, {"reverb_mix", 0.1f}, {"volume", -5}}));
constexpr auto kPipePrincipal = organ("008080000", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.5f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.6f}, {"reverb_mix", 0.55f}, {"reverb_decay", 5}, {"reverb_size", 0.9f}, {"volume", 3}}));
constexpr auto kPipeFull = organ("878878878", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.4f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.75f}, {"reverb_mix", 0.6f}, {"reverb_decay", 6}, {"reverb_size", 1}, {"volume", -3.5}}));
constexpr auto kPipeFlute = organ("608400000", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.7f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.3f}, {"reverb_mix", 0.5f}, {"reverb_decay", 4}, {"reverb_size", 0.8f}, {"volume", 6}}));

// ---- Synthesizers -----------------------------------------------------------------------------------

constexpr auto kSynthWarmPad = std::to_array<V>({{"synth_unison", 4}, {"synth_spread", 18}, {"synth_cutoff", 1400}, {"synth_filter_env", 0.2f}, {"synth_filter_attack", 1.2f}, {"synth_filter_decay", 3}, {"synth_filter_sustain", 0.6f}, {"synth_attack", 0.9f}, {"synth_sustain", 1}, {"synth_release", 1.8f}, {"synth_lfo_rate", 0.3f}, {"synth_lfo_filter", 0.08f}, {"fx_chorus", 0.35f}, {"reverb_mix", 0.45f}, {"reverb_decay", 3.5f}});
constexpr auto kSynthStrings = std::to_array<V>({{"synth_unison", 5}, {"synth_spread", 22}, {"synth_cutoff", 2400}, {"synth_key_track", 0.8f}, {"synth_filter_env", 0.1f}, {"synth_attack", 0.35f}, {"synth_sustain", 1}, {"synth_release", 0.9f}, {"synth_lfo_rate", 5.2f}, {"synth_vibrato", 0.14f}, {"fx_chorus", 0.5f}, {"reverb_mix", 0.4f}});
constexpr auto kSynthBrass = std::to_array<V>({{"synth_wave2", 1}, {"synth_unison", 2}, {"synth_spread", 10}, {"synth_cutoff", 700}, {"synth_filter_env", 0.55f}, {"synth_filter_attack", 0.07f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.5f}, {"synth_velocity", 0.8f}, {"synth_attack", 0.04f}, {"synth_sustain", 0.9f}, {"synth_release", 0.2f}, {"reverb_mix", 0.25f}});
constexpr auto kSynthChoir = std::to_array<V>({{"synth_wave1", 2}, {"synth_wave2", 0}, {"synth_osc2_mix", 0.35f}, {"synth_unison", 5}, {"synth_spread", 16}, {"synth_cutoff", 1200}, {"synth_resonance", 0.45f}, {"synth_filter_env", 0.08f}, {"synth_noise", 0.08f}, {"synth_attack", 0.6f}, {"synth_sustain", 1}, {"synth_release", 1.4f}, {"synth_lfo_rate", 4.6f}, {"synth_vibrato", 0.1f}, {"reverb_mix", 0.5f}, {"reverb_decay", 3}, {"volume", -2.5}});
constexpr auto kSynthBass = std::to_array<V>({{"synth_wave2", 1}, {"synth_osc2_semitones", -12}, {"synth_sub", 0.6f}, {"synth_cutoff", 320}, {"synth_resonance", 0.3f}, {"synth_filter_env", 0.35f}, {"synth_filter_decay", 0.25f}, {"synth_filter_sustain", 0.1f}, {"synth_key_track", 0.3f}, {"synth_decay", 0.5f}, {"synth_sustain", 0.7f}, {"synth_release", 0.08f}, {"reverb_mix", 0}, {"volume", -2}});
constexpr auto kSynthLead = std::to_array<V>({{"synth_unison", 3}, {"synth_spread", 12}, {"synth_cutoff", 1800}, {"synth_resonance", 0.35f}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.4f}, {"synth_sustain", 0.9f}, {"synth_release", 0.15f}, {"synth_lfo_rate", 5.5f}, {"synth_vibrato", 0.08f}, {"fx_delay", 0.25f}, {"fx_delay_time", 330}, {"reverb_mix", 0.25f}});
constexpr auto kSynthGlass = std::to_array<V>({{"synth_wave1", 3}, {"synth_wave2", 3}, {"synth_osc2_semitones", 12}, {"synth_osc2_mix", 0.6f}, {"synth_detune", 4}, {"synth_cutoff", 7000}, {"synth_filter_env", 0.1f}, {"synth_decay", 2.4f}, {"synth_sustain", 0.25f}, {"synth_release", 1.2f}, {"fx_chorus", 0.3f}, {"reverb_mix", 0.45f}, {"volume", 6}});
constexpr auto kSynthSweep = std::to_array<V>({{"synth_unison", 3}, {"synth_spread", 24}, {"synth_cutoff", 300}, {"synth_resonance", 0.55f}, {"synth_filter_env", 0.5f}, {"synth_filter_attack", 3}, {"synth_filter_decay", 4}, {"synth_filter_sustain", 0.5f}, {"synth_filter_release", 2}, {"synth_attack", 0.3f}, {"synth_sustain", 1}, {"synth_release", 2}, {"fx_phaser", 0.5f}, {"fx_phaser_rate", 0.15f}, {"reverb_mix", 0.5f}});

// Classic polysynth concepts: pulse width, sync, Poly Mod, filter types, Vintage, Pan Spread.
constexpr auto kSyStadiumBrass = std::to_array<V>({{"synth_cutoff", 520}, {"synth_resonance", 0.12f}, {"synth_filter_env", 0.55f}, {"synth_filter_attack", 0.07f}, {"synth_filter_decay", 0.6f}, {"synth_filter_sustain", 0.45f}, {"synth_filter_release", 0.3f}, {"synth_attack", 0.02f}, {"synth_sustain", 0.9f}, {"synth_release", 0.28f}, {"synth_detune", 9}, {"synth_drive", 0.15f}, {"synth_vintage", 0.35f}, {"synth_pan_spread", 0.5f}, {"fx_chorus", 0.15f}, {"reverb_mix", 0.22f}, {"volume", -4}});
constexpr auto kSyFanfare = std::to_array<V>({{"synth_filter_type", 1}, {"synth_cutoff", 420}, {"synth_resonance", 0.15f}, {"synth_filter_env", 0.6f}, {"synth_filter_attack", 0.16f}, {"synth_filter_decay", 0.9f}, {"synth_filter_sustain", 0.55f}, {"synth_attack", 0.09f}, {"synth_sustain", 0.95f}, {"synth_release", 0.35f}, {"synth_detune", 6}, {"synth_vintage", 0.3f}, {"synth_pan_spread", 0.4f}, {"reverb_mix", 0.28f}});
constexpr auto kSyPowerStabs = std::to_array<V>({{"synth_wave2", 1}, {"synth_filter_type", 1}, {"synth_cutoff", 700}, {"synth_resonance", 0.2f}, {"synth_filter_env", 0.55f}, {"synth_filter_attack", 0.005f}, {"synth_filter_decay", 0.22f}, {"synth_filter_sustain", 0.15f}, {"synth_attack", 0.003f}, {"synth_decay", 0.35f}, {"synth_sustain", 0.55f}, {"synth_release", 0.14f}, {"synth_drive", 0.25f}, {"synth_detune", 10}, {"synth_vintage", 0.2f}, {"reverb_mix", 0.14f}, {"volume", 3}});
constexpr auto kSyHollowPoly = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.35f}, {"synth_lfo_pulse", 0.5f}, {"synth_lfo_rate", 0.55f}, {"synth_detune", 5}, {"synth_cutoff", 1500}, {"synth_filter_env", 0.15f}, {"synth_attack", 0.25f}, {"synth_sustain", 1}, {"synth_release", 0.9f}, {"synth_vintage", 0.3f}, {"synth_pan_spread", 0.6f}, {"fx_chorus", 0.2f}, {"reverb_mix", 0.35f}, {"volume", -6}});
constexpr auto kSySilkStrings = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 0}, {"synth_osc2_mix", 0.45f}, {"synth_pulse_width", 0.4f}, {"synth_lfo_pulse", 0.35f}, {"synth_lfo_rate", 4.8f}, {"synth_vibrato", 0.12f}, {"synth_lfo_delay", 0.9f}, {"synth_unison", 3}, {"synth_spread", 12}, {"synth_cutoff", 2600}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0.08f}, {"synth_attack", 0.42f}, {"synth_sustain", 1}, {"synth_release", 0.8f}, {"synth_vintage", 0.25f}, {"fx_chorus", 0.45f}, {"reverb_mix", 0.38f}, {"volume", -6}});
constexpr auto kSyVelvetPad = std::to_array<V>({{"synth_filter_type", 1}, {"synth_unison", 3}, {"synth_spread", 14}, {"synth_cutoff", 620}, {"synth_resonance", 0.1f}, {"synth_filter_env", 0.22f}, {"synth_filter_attack", 1.4f}, {"synth_filter_decay", 3}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.7f}, {"synth_sustain", 1}, {"synth_release", 1.6f}, {"synth_vintage", 0.35f}, {"synth_pan_spread", 0.4f}, {"synth_lfo_rate", 0.2f}, {"synth_lfo_filter", 0.08f}, {"fx_chorus", 0.25f}, {"reverb_mix", 0.45f}});
constexpr auto kSyNightAir = std::to_array<V>({{"synth_filter_type", 4}, {"synth_cutoff", 900}, {"synth_resonance", 0.45f}, {"synth_noise", 0.12f}, {"synth_unison", 3}, {"synth_spread", 20}, {"synth_attack", 0.9f}, {"synth_sustain", 1}, {"synth_release", 1.8f}, {"synth_lfo_rate", 0.12f}, {"synth_lfo_filter", 0.45f}, {"synth_filter_env", 0}, {"synth_pan_spread", 0.7f}, {"reverb_mix", 0.5f}});
constexpr auto kSyVowelPad = std::to_array<V>({{"synth_filter_type", 2}, {"synth_cutoff", 850}, {"synth_resonance", 0.55f}, {"synth_unison", 4}, {"synth_spread", 12}, {"synth_filter_env", 0.12f}, {"synth_attack", 0.45f}, {"synth_sustain", 1}, {"synth_release", 1.2f}, {"synth_lfo_rate", 0.28f}, {"synth_lfo_filter", 0.32f}, {"synth_lfo_shape", 1}, {"synth_vibrato", 0.05f}, {"synth_lfo_delay", 1.2f}, {"synth_vintage", 0.3f}, {"reverb_mix", 0.42f}, {"volume", 4}});
constexpr auto kSyWornCassette = std::to_array<V>({{"synth_wave2", 2}, {"synth_filter_type", 1}, {"synth_cutoff", 900}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 1.6f}, {"synth_filter_sustain", 0.4f}, {"synth_attack", 0.05f}, {"synth_sustain", 0.7f}, {"synth_decay", 1.8f}, {"synth_release", 0.7f}, {"synth_vintage", 1}, {"synth_vibrato", 0.04f}, {"synth_lfo_rate", 0.7f}, {"tone", -1.5f}, {"reverb_mix", 0.22f}});
constexpr auto kSyPolarSweep = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_lfo_pulse", 0.4f}, {"synth_lfo_rate", 0.18f}, {"synth_cutoff", 260}, {"synth_resonance", 0.42f}, {"synth_filter_type", 1}, {"synth_filter_env", 0.52f}, {"synth_filter_attack", 5}, {"synth_filter_decay", 6}, {"synth_filter_sustain", 0.3f}, {"synth_filter_release", 2.5f}, {"synth_attack", 0.4f}, {"synth_sustain", 1}, {"synth_release", 2}, {"synth_pan_spread", 0.8f}, {"reverb_mix", 0.5f}, {"volume", -5.5f}});
constexpr auto kSyPolyBells = std::to_array<V>({{"synth_wave1", 3}, {"synth_wave2", 3}, {"synth_osc2_semitones", 19}, {"synth_detune", 3}, {"synth_osc2_mix", 0.15f}, {"synth_poly_osc", 0.16f}, {"synth_poly_env", 0.05f}, {"synth_filter_env", 0.15f}, {"synth_filter_decay", 1.2f}, {"synth_filter_sustain", 0}, {"synth_cutoff", 6000}, {"synth_attack", 0.002f}, {"synth_decay", 3}, {"synth_sustain", 0}, {"synth_release", 1.4f}, {"fx_chorus", 0.1f}, {"reverb_mix", 0.35f}, {"volume", 5}});
constexpr auto kSyClangKeys = std::to_array<V>({{"synth_wave1", 2}, {"synth_wave2", 1}, {"synth_osc2_semitones", 7}, {"synth_detune", 11}, {"synth_osc2_mix", 0.3f}, {"synth_poly_osc", 0.3f}, {"synth_poly_env", 0.1f}, {"synth_cutoff", 2200}, {"synth_filter_env", 0.4f}, {"synth_filter_decay", 0.7f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 2.4f}, {"synth_sustain", 0.22f}, {"synth_release", 0.5f}, {"synth_vintage", 0.15f}, {"reverb_mix", 0.25f}, {"volume", 6}});
constexpr auto kSyPolyKeys = std::to_array<V>({{"synth_wave2", 1}, {"synth_filter_type", 1}, {"synth_cutoff", 480}, {"synth_resonance", 0.18f}, {"synth_filter_env", 0.42f}, {"synth_filter_attack", 0.002f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.12f}, {"synth_attack", 0.002f}, {"synth_decay", 1.6f}, {"synth_sustain", 0.35f}, {"synth_release", 0.35f}, {"synth_detune", 8}, {"synth_vintage", 0.3f}, {"synth_pan_spread", 0.5f}, {"fx_chorus", 0.3f}, {"reverb_mix", 0.25f}, {"volume", 7.5f}});
constexpr auto kSySoftMallet = std::to_array<V>({{"synth_wave1", 2}, {"synth_wave2", 3}, {"synth_osc2_semitones", 12}, {"synth_osc2_mix", 0.25f}, {"synth_cutoff", 900}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.25f}, {"synth_filter_sustain", 0.05f}, {"synth_attack", 0.002f}, {"synth_decay", 1.8f}, {"synth_sustain", 0}, {"synth_release", 0.5f}, {"synth_vintage", 0.12f}, {"reverb_mix", 0.3f}, {"volume", 9}});
constexpr auto kSyNasalClav = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.15f}, {"synth_detune", 4}, {"synth_filter_type", 3}, {"synth_cutoff", 420}, {"synth_resonance", 0.3f}, {"synth_filter_env", 0.15f}, {"synth_filter_decay", 0.15f}, {"synth_filter_sustain", 0}, {"synth_attack", 0.002f}, {"synth_decay", 0.45f}, {"synth_sustain", 0.5f}, {"synth_release", 0.12f}, {"reverb_mix", 0.1f}, {"volume", 6}});
constexpr auto kSyRandomRain = std::to_array<V>({{"synth_filter_type", 1}, {"synth_cutoff", 800}, {"synth_resonance", 0.55f}, {"synth_lfo_shape", 4}, {"synth_lfo_rate", 7}, {"synth_lfo_filter", 0.55f}, {"synth_filter_env", 0.1f}, {"synth_attack", 0.03f}, {"synth_sustain", 0.9f}, {"synth_release", 0.9f}, {"synth_pan_spread", 0.8f}, {"fx_delay", 0.3f}, {"reverb_mix", 0.35f}});
constexpr auto kSyTidalPulse = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 0}, {"synth_cutoff", 500}, {"synth_resonance", 0.35f}, {"synth_lfo_shape", 3}, {"synth_lfo_rate", 3.2f}, {"synth_lfo_filter", 0.5f}, {"synth_filter_env", 0.1f}, {"synth_attack", 0.05f}, {"synth_sustain", 1}, {"synth_release", 0.5f}, {"synth_unison", 2}, {"synth_spread", 10}, {"reverb_mix", 0.3f}, {"volume", -7}});
constexpr auto kSyCathedralPad = std::to_array<V>({{"synth_unison", 5}, {"synth_spread", 16}, {"synth_cutoff", 2100}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0.1f}, {"synth_filter_attack", 2}, {"synth_attack", 1.3f}, {"synth_sustain", 1}, {"synth_release", 3}, {"synth_vintage", 0.2f}, {"synth_pan_spread", 0.5f}, {"synth_lfo_rate", 0.15f}, {"synth_lfo_filter", 0.05f}, {"fx_chorus", 0.2f}, {"reverb_mix", 0.6f}, {"reverb_size", 0.9f}});
constexpr auto kSyRubberBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_wave2", 1}, {"synth_osc2_semitones", -12}, {"synth_cutoff", 240}, {"synth_resonance", 0.48f}, {"synth_filter_env", 0.42f}, {"synth_filter_attack", 0.002f}, {"synth_filter_decay", 0.24f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.5f}, {"synth_sustain", 0.7f}, {"synth_release", 0.1f}, {"synth_glide", 0.03f}, {"reverb_mix", 0.04f}, {"volume", 10.5f}});
constexpr auto kSyRoundMono = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_osc2_semitones", -12}, {"synth_sub", 0.35f}, {"synth_cutoff", 420}, {"synth_resonance", 0.12f}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.35f}, {"synth_filter_sustain", 0.3f}, {"synth_attack", 0.003f}, {"synth_sustain", 0.9f}, {"synth_release", 0.12f}, {"synth_vintage", 0.2f}, {"reverb_mix", 0.04f}, {"volume", 4.5f}});
constexpr auto kSyPluckBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_wave1", 1}, {"synth_wave2", 0}, {"synth_pulse_width", 0.3f}, {"synth_osc2_semitones", -12}, {"synth_cutoff", 420}, {"synth_resonance", 0.32f}, {"synth_filter_env", 0.48f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.14f}, {"synth_filter_sustain", 0.12f}, {"synth_attack", 0.001f}, {"synth_decay", 0.5f}, {"synth_sustain", 0.62f}, {"synth_release", 0.08f}, {"reverb_mix", 0.03f}, {"volume", 9}});
constexpr auto kSyDrivenBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_wave2", 1}, {"synth_osc2_semitones", -12}, {"synth_detune", 9}, {"synth_cutoff", 520}, {"synth_resonance", 0.3f}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.25f}, {"synth_drive", 0.65f}, {"synth_attack", 0.002f}, {"synth_sustain", 0.9f}, {"synth_release", 0.1f}, {"reverb_mix", 0.05f}});
constexpr auto kSySlideBass = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_filter_type", 1}, {"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_pulse_width", 0.5f}, {"synth_cutoff", 300}, {"synth_resonance", 0.62f}, {"synth_filter_env", 0.42f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.6f}, {"synth_sustain", 0.5f}, {"synth_release", 0.08f}, {"synth_glide", 0.09f}, {"reverb_mix", 0.04f}, {"volume", 5.5f}});
constexpr auto kSySyncLead = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_sync", 1}, {"synth_poly_env", 0.5f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.24f}, {"synth_filter_env", 0.25f}, {"synth_osc2_mix", 0.1f}, {"synth_detune", 0}, {"synth_cutoff", 3200}, {"synth_attack", 0.002f}, {"synth_sustain", 0.9f}, {"synth_release", 0.18f}, {"synth_glide", 0.015f}, {"fx_delay", 0.18f}, {"reverb_mix", 0.2f}});
constexpr auto kSySyncSweep = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_sync", 1}, {"synth_poly_env", 0.38f}, {"synth_filter_attack", 1.4f}, {"synth_filter_decay", 2}, {"synth_filter_sustain", 0.6f}, {"synth_filter_env", 0.15f}, {"synth_osc2_mix", 0.15f}, {"synth_detune", 0}, {"synth_drive", 0.2f}, {"synth_cutoff", 2600}, {"synth_attack", 0.01f}, {"synth_sustain", 1}, {"synth_release", 0.3f}, {"synth_glide", 0.04f}, {"reverb_mix", 0.26f}});
constexpr auto kSySingingLead = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave2", 1}, {"synth_unison", 2}, {"synth_spread", 8}, {"synth_cutoff", 1700}, {"synth_resonance", 0.28f}, {"synth_filter_env", 0.25f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.02f}, {"synth_sustain", 0.95f}, {"synth_release", 0.25f}, {"synth_glide", 0.1f}, {"synth_vibrato", 0.2f}, {"synth_lfo_rate", 5.6f}, {"synth_lfo_delay", 0.7f}, {"fx_delay", 0.22f}, {"reverb_mix", 0.26f}});
constexpr auto kSySquareSolo = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_pulse_width", 0.28f}, {"synth_noise", 0.03f}, {"synth_filter_type", 1}, {"synth_cutoff", 1900}, {"synth_resonance", 0.2f}, {"synth_filter_env", 0.12f}, {"synth_attack", 0.012f}, {"synth_sustain", 0.9f}, {"synth_release", 0.16f}, {"synth_glide", 0.02f}, {"synth_vibrato", 0.12f}, {"synth_lfo_rate", 5.2f}, {"synth_lfo_delay", 0.5f}, {"reverb_mix", 0.2f}});
constexpr auto kSyWhistle = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 3}, {"synth_wave2", 2}, {"synth_osc2_mix", 0.15f}, {"synth_osc2_semitones", 12}, {"synth_detune", 0}, {"synth_noise", 0.03f}, {"synth_cutoff", 4000}, {"synth_filter_env", 0}, {"synth_attack", 0.05f}, {"synth_sustain", 1}, {"synth_release", 0.25f}, {"synth_glide", 0.06f}, {"synth_vibrato", 0.16f}, {"synth_lfo_rate", 5.4f}, {"synth_lfo_delay", 0.8f}, {"fx_delay", 0.2f}, {"reverb_mix", 0.32f}});
constexpr auto kSyGrowlLead = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_poly_dest", 2}, {"synth_poly_osc", 0.3f}, {"synth_poly_env", 0.2f}, {"synth_osc2_semitones", -12}, {"synth_filter_type", 1}, {"synth_cutoff", 800}, {"synth_resonance", 0.4f}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.4f}, {"synth_drive", 0.4f}, {"synth_attack", 0.005f}, {"synth_sustain", 0.9f}, {"synth_release", 0.15f}, {"synth_glide", 0.02f}, {"reverb_mix", 0.16f}});
constexpr auto kSyWideGlide = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_unison", 3}, {"synth_spread", 18}, {"synth_cutoff", 2200}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.45f}, {"synth_attack", 0.01f}, {"synth_sustain", 0.95f}, {"synth_release", 0.25f}, {"synth_glide", 0.22f}, {"fx_delay", 0.18f}, {"reverb_mix", 0.24f}});

// ---- Particles ----------------------------------------------------------------------------------------

constexpr auto kPartStardust = std::to_array<V>({{"particle_density", 14}, {"particle_size", 120}, {"particle_shimmer", 0.4f}, {"particle_spread", 8}, {"reverb_mix", 0.5f}, {"reverb_decay", 4}, {"fx_delay", 0.25f}, {"fx_delay_time", 420}});
constexpr auto kPartBells = std::to_array<V>({{"particle_density", 7}, {"particle_size", 500}, {"particle_shimmer", 0.25f}, {"particle_spread", 2}, {"particle_bloom", 0.02f}, {"particle_fade", 4}, {"reverb_mix", 0.55f}, {"reverb_decay", 5}});
constexpr auto kPartGlassRain = std::to_array<V>({{"particle_source", 2}, {"particle_density", 45}, {"particle_size", 40}, {"particle_spread", 30}, {"particle_shimmer", 0.5f}, {"particle_scatter", 1}, {"particle_bloom", 0.05f}, {"reverb_mix", 0.4f}});
constexpr auto kPartBreath = std::to_array<V>({{"particle_source", 4}, {"particle_density", 60}, {"particle_size", 300}, {"particle_spread", 25}, {"particle_shimmer", 0.05f}, {"particle_bloom", 1.2f}, {"particle_fade", 3}, {"reverb_mix", 0.5f}, {"volume", 2}});
constexpr auto kPartDrift = std::to_array<V>({{"particle_source", 0}, {"particle_density", 20}, {"particle_size", 700}, {"particle_spread", 6}, {"particle_shimmer", 0.1f}, {"particle_bloom", 1.5f}, {"particle_fade", 6}, {"reverb_mix", 0.6f}, {"reverb_decay", 6}, {"fx_chorus", 0.3f}, {"volume", 5}});
constexpr auto kPartHaze = std::to_array<V>({{"particle_source", 3}, {"particle_density", 80}, {"particle_size", 220}, {"particle_spread", 14}, {"particle_shimmer", 0.6f}, {"particle_bloom", 0.8f}, {"particle_fade", 2.5f}, {"reverb_mix", 0.45f}, {"fx_phaser", 0.3f}, {"fx_phaser_rate", 0.2f}});

constexpr auto kPartFireflies = std::to_array<V>({{"particle_source", 0}, {"particle_density", 9}, {"particle_size", 70}, {"particle_spread", 40}, {"particle_shimmer", 0.5f}, {"particle_scatter", 1}, {"particle_bloom", 0.03f}, {"particle_fade", 2}, {"reverb_mix", 0.45f}, {"reverb_decay", 3.5f}});
constexpr auto kPartSnowfall = std::to_array<V>({{"particle_source", 2}, {"particle_density", 6}, {"particle_size", 650}, {"particle_spread", 5}, {"particle_shimmer", 0.35f}, {"particle_scatter", 0.9f}, {"particle_bloom", 0.4f}, {"particle_fade", 5}, {"reverb_mix", 0.6f}, {"reverb_decay", 6}});
constexpr auto kPartIceCavern = std::to_array<V>({{"particle_source", 2}, {"particle_density", 18}, {"particle_size", 260}, {"particle_spread", 3}, {"particle_shimmer", 0.15f}, {"particle_bloom", 0.1f}, {"particle_fade", 6}, {"fx_delay", 0.35f}, {"fx_delay_time", 540}, {"fx_delay_feedback", 0.55f}, {"reverb_mix", 0.7f}, {"reverb_decay", 8}, {"reverb_size", 1}});
constexpr auto kPartAurora = std::to_array<V>({{"particle_source", 3}, {"particle_density", 35}, {"particle_size", 600}, {"particle_spread", 9}, {"particle_shimmer", 0.3f}, {"particle_bloom", 1.5f}, {"particle_fade", 5}, {"fx_chorus", 0.5f}, {"fx_phaser", 0.25f}, {"fx_phaser_rate", 0.1f}, {"reverb_mix", 0.55f}, {"reverb_decay", 5}, {"volume", 1}});
constexpr auto kPartDustMotes = std::to_array<V>({{"particle_source", 4}, {"particle_density", 28}, {"particle_size", 45}, {"particle_spread", 300}, {"particle_shimmer", 0.2f}, {"particle_scatter", 1}, {"particle_bloom", 0.3f}, {"particle_fade", 2.5f}, {"reverb_mix", 0.5f}});
constexpr auto kPartComet = std::to_array<V>({{"particle_density", 24}, {"particle_size", 90}, {"particle_spread", 16}, {"particle_shimmer", 0.75f}, {"particle_bloom", 0.01f}, {"particle_fade", 7}, {"fx_delay", 0.5f}, {"fx_delay_time", 280}, {"fx_delay_feedback", 0.65f}, {"reverb_mix", 0.5f}, {"volume", -2}});
constexpr auto kPartTide = std::to_array<V>({{"particle_source", 0}, {"particle_density", 45}, {"particle_size", 450}, {"particle_spread", 20}, {"particle_shimmer", 0.05f}, {"particle_bloom", 1.5f}, {"particle_fade", 8}, {"fx_phaser", 0.4f}, {"fx_phaser_rate", 0.07f}, {"reverb_mix", 0.6f}, {"reverb_decay", 7}, {"volume", 2}});
constexpr auto kPartSwarm = std::to_array<V>({{"particle_source", 3}, {"particle_density", 180}, {"particle_size", 25}, {"particle_spread", 110}, {"particle_shimmer", 0.1f}, {"particle_scatter", 1}, {"particle_bloom", 0.15f}, {"particle_fade", 0.8f}, {"reverb_mix", 0.3f}, {"volume", -4}});
constexpr auto kPartLantern = std::to_array<V>({{"particle_source", 0}, {"particle_density", 30}, {"particle_size", 320}, {"particle_spread", 4}, {"particle_shimmer", 0.12f}, {"particle_bloom", 0.6f}, {"particle_fade", 3}, {"fx_chorus", 0.4f}, {"reverb_mix", 0.4f}});
constexpr auto kPartPrism = std::to_array<V>({{"particle_source", 1}, {"particle_density", 50}, {"particle_size", 110}, {"particle_spread", 7}, {"particle_shimmer", 1}, {"particle_scatter", 1}, {"particle_bloom", 0.05f}, {"particle_fade", 2}, {"reverb_mix", 0.5f}});
constexpr auto kPartWhisper = std::to_array<V>({{"particle_source", 4}, {"particle_density", 90}, {"particle_size", 500}, {"particle_spread", 60}, {"particle_shimmer", 0}, {"particle_bloom", 1.8f}, {"particle_fade", 4}, {"reverb_mix", 0.55f}, {"reverb_decay", 5}, {"volume", 3.5}});
constexpr auto kPartScatter = std::to_array<V>({{"particle_source", 1}, {"particle_density", 22}, {"particle_size", 60}, {"particle_spread", 1200}, {"particle_shimmer", 0.2f}, {"particle_scatter", 1}, {"particle_bloom", 0.02f}, {"particle_fade", 1.5f}, {"fx_delay", 0.3f}, {"fx_delay_time", 190}, {"reverb_mix", 0.4f}});
constexpr auto kPartMoonGlass = std::to_array<V>({{"particle_source", 2}, {"particle_density", 12}, {"particle_size", 800}, {"particle_spread", 2}, {"particle_shimmer", 0.5f}, {"particle_bloom", 1}, {"particle_fade", 9}, {"reverb_mix", 0.65f}, {"reverb_decay", 7}, {"reverb_size", 1}, {"volume", 4.0f}});
constexpr auto kPartCandle = std::to_array<V>({{"particle_source", 0}, {"particle_density", 16}, {"particle_size", 160}, {"particle_spread", 25}, {"particle_shimmer", 0}, {"particle_scatter", 0.3f}, {"particle_bloom", 0.08f}, {"particle_fade", 1.2f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.4f}, {"volume", -2.5}});

// ---- Layers & Splits ----------------------------------------------------------------------------------

constexpr int32_t kLower = HK_PART_LOWER, kCoupled = HK_PART_COUPLED, kPedal = HK_PART_PEDAL;
constexpr auto kAddPad = std::to_array<PresetLayer>({{kCoupled, "Warm Pad", -9}});
constexpr auto kAddPadSoft = std::to_array<PresetLayer>({{kCoupled, "Warm Pad", -12}});
constexpr auto kAddStrings = std::to_array<PresetLayer>({{kCoupled, "Analog Strings", -8}});
constexpr auto kAddChoir = std::to_array<PresetLayer>({{kCoupled, "Choir Pad", -9}});
constexpr auto kAddStardust = std::to_array<PresetLayer>({{kCoupled, "Stardust", -8}});
constexpr auto kAddBells = std::to_array<PresetLayer>({{kCoupled, "Frozen Bells", -9}});
constexpr auto kAddHaze = std::to_array<PresetLayer>({{kCoupled, "Shimmer Haze", -8}});
constexpr auto kAddDrift = std::to_array<PresetLayer>({{kCoupled, "Deep Drift", -6}});
constexpr auto kAddGlassRain = std::to_array<PresetLayer>({{kCoupled, "Glass Rain", -9}});
constexpr auto kAddBallad = std::to_array<PresetLayer>({{kCoupled, "Ballad Organ", -8}});
constexpr auto kAddGospel = std::to_array<PresetLayer>({{kCoupled, "Gospel", -6}});
constexpr auto kAddBrass = std::to_array<PresetLayer>({{kCoupled, "Brass Stabs", -6}});
constexpr auto kAddSilk = std::to_array<PresetLayer>({{kCoupled, "Silk Strings", -8}});
constexpr auto kAddVelvet = std::to_array<PresetLayer>({{kCoupled, "Velvet Pad", -9}});
constexpr auto kAddPolyBrass = std::to_array<PresetLayer>({{kCoupled, "Stadium Brass", -7}});
constexpr auto kAddPolyKeys = std::to_array<PresetLayer>({{kCoupled, "Poly Keys", -7}});
constexpr auto kSplitRoundBass = std::to_array<PresetLayer>({{kLower, "Round Mono", 0, 0, 0, 47}});
constexpr auto kSplitRubberBass = std::to_array<PresetLayer>({{kLower, "Rubber Bass", 0, 0, 0, 47}});
constexpr auto kSplitOrgan = std::to_array<PresetLayer>({{kLower, "Gospel", -2}});
constexpr auto kSplitBass = std::to_array<PresetLayer>({{kLower, "Sub Bass", 0, 0, 0, 47}});
constexpr auto kSplitPiano = std::to_array<PresetLayer>({{kLower, "Studio Grand", 0, 0, 0, 59}});
constexpr auto kPedalBass = std::to_array<PresetLayer>({{kPedal, "Sub Bass", -2}});
constexpr auto kPedalOrgan = std::to_array<PresetLayer>({{kPedal, "Full Pipe", -2}});

constexpr std::array<V, 0> kNoChange{};
constexpr auto kRain = std::to_array<V>({{"ambience_scene", 1}, {"ambience_level", 0.5f}});
constexpr auto kRainSoft = std::to_array<V>({{"ambience_scene", 1}, {"ambience_level", 0.4f}, {"ambience_motion", 0.3f}, {"ambience_tone", -0.3f}});
constexpr auto kVinyl = std::to_array<V>({{"ambience_scene", 5}, {"ambience_level", 0.55f}});
constexpr auto kOcean = std::to_array<V>({{"ambience_scene", 3}, {"ambience_level", 0.5f}});
constexpr auto kWind = std::to_array<V>({{"ambience_scene", 2}, {"ambience_level", 0.45f}});
constexpr auto kRoomTone = std::to_array<V>({{"ambience_scene", 4}, {"ambience_level", 0.5f}});
constexpr auto kStormy = std::to_array<V>({{"ambience_scene", 6}, {"ambience_level", 0.5f}, {"ambience_distance", 0.25f}, {"ambience_duck", 0.4f}});
constexpr auto kForest = std::to_array<V>({{"ambience_scene", 9}, {"ambience_level", 0.5f}, {"ambience_distance", 0.15f}});
constexpr auto kFireAndRain = std::to_array<V>({{"ambience_scene", 8}, {"ambience_scene2", 1}, {"ambience_blend", 0.42f}, {"ambience_level", 0.5f}, {"ambience_motion", 0.35f}, {"ambience_duck", 0.3f}});
constexpr auto kSummerNight = std::to_array<V>({{"ambience_scene", 10}, {"ambience_level", 0.5f}, {"ambience_distance", 0.25f}, {"ambience_width", 1.3f}});
constexpr auto kCafe = std::to_array<V>({{"ambience_scene", 13}, {"ambience_level", 0.5f}, {"ambience_distance", 0.2f}, {"ambience_duck", 0.5f}});
constexpr auto kCityRain = std::to_array<V>({{"ambience_scene", 12}, {"ambience_scene2", 1}, {"ambience_level", 0.45f}, {"ambience_distance", 0.4f}, {"ambience_motion", 0.3f}});
constexpr auto kCave = std::to_array<V>({{"ambience_scene", 11}, {"ambience_level", 0.55f}, {"ambience_motion", 0.3f}});
constexpr auto kStream = std::to_array<V>({{"ambience_scene", 7}, {"ambience_scene2", 9}, {"ambience_blend", 0.4f}, {"ambience_level", 0.45f}, {"ambience_distance", 0.2f}});

// ---- Studio Tools ---------------------------------------------------------------------------------
constexpr std::array kAnechoic = std::to_array<V>({{"reverb_mix", 0.0f}, {"mechanical_noise", 0.0f}, {"hammer_knock", 0.0f}});
constexpr std::array kDryStrings = std::to_array<V>({{"reverb_mix", 0.0f}, {"soundboard_body", 0.0f}, {"sympathetic", 0.0f}, {"mechanical_noise", 0.0f}, {"hammer_knock", 0.0f}, {"volume", 6.0f}});

#define P(name, cat, desc, tags, inst, values) Preset{name, cat, desc, tags, inst, values}
#define L(name, desc, tags, inst, base, values, layers) Preset{name, "Layers & Splits", desc, tags, inst, values, base, layers}
constexpr std::array kPresets = std::to_array<Preset>({
    P("Concert Grand", "Grand Pianos", "Nine-foot concert grand on stage, balanced and articulate.", "classical,balanced,stage", kAcoustic, kConcert),
    P("Concert Grand Bright", "Grand Pianos", "The concert grand with harder, freshly voiced hammers.", "bright,pop,present", kAcoustic, kConcertBright),
    P("Concert Grand Warm", "Grand Pianos", "Softer, mellow voicing with a rounder bass.", "warm,dark,mellow,classical", kAcoustic, kConcertWarm),
    P("Concert Hall", "Grand Pianos", "The concert grand in a large, reverberant hall.", "hall,classical,reverb,big", kAcoustic, kHall),
    P("Studio Grand", "Grand Pianos", "Close stereo miking in a tight recording room.", "close,studio,wide,pop", kAcoustic, kStudio),
    P("Intimate", "Grand Pianos", "Softer voicing close-miked in a small room.", "soft,close,warm,ballad", kAcoustic, kIntimate),
    P("Jazz Club", "Grand Pianos", "Round, slightly dark grand in a small club.", "jazz,warm,club", kAcoustic, kJazzClub),
    P("Chamber Grand", "Grand Pianos", "A 6' grand: lighter bass, quicker response.", "chamber,medium,classical", kAcoustic, kChamber),
    P("Baby Grand", "Grand Pianos", "A 5' grand with shorter, stiffer bass strings.", "small,home,living room", kAcoustic, kBaby),
    P("Pop Ballad", "Grand Pianos", "Glossy, wide piano for ballads.", "pop,ballad,wide,reverb", kAcoustic, kBallad),
    P("Bright Pop", "Grand Pianos", "Hard, present voicing that cuts through a mix.", "bright,pop,mix", kAcoustic, kBright),
    P("Rock Piano", "Grand Pianos", "Hard hammers, forward tone, little room.", "rock,bright,hard,band", kAcoustic, kRock),
    P("Cinematic Grand", "Grand Pianos", "Soft voicing in a vast space for film scores.", "film,ambient,reverb,soft", kAcoustic, kCinematic),

    P("Studio Upright", "Uprights & Vintage", "Well-kept upright, close-miked: punchy and focused.", "upright,studio,focused", kAcoustic, kStudioUpright),
    P("Parlour Upright", "Uprights & Vintage", "Small home upright with a boxy body.", "upright,home,boxy", kAcoustic, kParlour),
    P("Old Upright", "Uprights & Vintage", "Tired strings, drifting unisons, worn felts.", "upright,vintage,detuned,lofi", kAcoustic, kOldUpright),
    P("Honky Tonk", "Uprights & Vintage", "Wildly detuned unisons and a short, bright sustain.", "honky tonk,detuned,ragtime", kAcoustic, kHonkyTonk),
    P("Saloon", "Uprights & Vintage", "Bar-room upright: bright, loose and a little out of tune.", "saloon,western,detuned", kAcoustic, kSaloon),
    P("Practice Upright", "Uprights & Vintage", "Upright with the practice rail engaged: soft and muffled.", "upright,soft,muted,practice", kAcoustic, kPractice),

    P("Felt Piano", "Felt & Creative", "Muted felt piano: soft, breathy and close.", "felt,muted,intimate,lofi", kAcoustic, kFelt),
    P("Ambient Felt", "Felt & Creative", "Felt piano floating in a long, dark reverb.", "felt,ambient,reverb,soft", kAcoustic, kAmbientFelt),
    P("Lullaby", "Felt & Creative", "Gentle, round and resonant.", "soft,warm,sympathetic", kAcoustic, kLullaby),
    P("Dream Hall", "Felt & Creative", "Every string open, long sustain, huge space.", "ambient,sympathetic,reverb,wide", kAcoustic, kDreamHall),
    P("Bell Grand", "Felt & Creative", "Extremely stiff strings struck near the end: metallic, bell-like.", "bell,metallic,experimental", kAcoustic, kBellGrand),
    P("Pure Strings", "Felt & Creative", "Perfectly harmonic, perfectly tuned strings: an impossible piano.", "harmonic,synthetic,experimental", kAcoustic, kPureStrings),
    P("Wide Open", "Felt & Creative", "Extra-wide stereo with open sympathetic resonance.", "wide,stereo,resonant", kAcoustic, kWideOpen),

    P("Fortepiano", "Early Keyboards", "Viennese fortepiano c. 1800: light leather hammers, quick decay, A = 430 Hz.", "classical,period,mozart,beethoven", kAcoustic, kFortepiano),
    P("Harpsichord 8'", "Early Keyboards", "Two 8' choirs plucked by quills, A = 415 Hz.", "baroque,bach,plucked", kAcoustic, kHarpsichord),
    P("Harpsichord Single 8'", "Early Keyboards", "One register: a single string on every key, plain and clear.", "baroque,bach,plucked,single", kAcoustic, kHarpsichordSingle),
    P("Harpsichord 8' + 4'", "Early Keyboards", "Full registration with the bright 4' octave choir.", "baroque,plucked,bright,full", kAcoustic, kHarpsichord84),
    P("Lute Stop", "Early Keyboards", "Harpsichord with the buff stop: muted, lute-like plucks.", "baroque,plucked,muted,lute", kAcoustic, kLute),

    P("Tine Stage", "Electric Pianos", "Classic Rhodes-style tine electric piano straight into the amp.", "tine,classic,soul,funk,rhodes,rhodes-style", kElectric, kTineStage),
    P("Tine Suitcase", "Electric Pianos", "Rhodes-style tines with the stereo vibrato of a suitcase amp.", "tine,tremolo,stereo,soul,rhodes,rhodes-style", kElectric, kTineSuitcase),
    P("Tine Bell", "Electric Pianos", "Rhodes-style tines with hard tips and an offset pickup: glassy bell attack.", "tine,bell,bright,rhodes,rhodes-style", kElectric, kTineBell),
    P("Tine Mellow", "Electric Pianos", "Rhodes-style tines with soft tips and rolled-off treble: warm and round.", "tine,mellow,warm,jazz,rhodes,rhodes-style", kElectric, kTineMellow),
    P("Tine Bark", "Electric Pianos", "Rhodes-style tines close to the pickups into a pushed amp: growling attack.", "tine,bark,drive,funk,rock,rhodes,rhodes-style", kElectric, kTineBark),
    P("Tine Eighties", "Electric Pianos", "Bright, bell-heavy Rhodes-style tines with a shimmer of tremolo.", "tine,80s,bright,ballad,rhodes,rhodes-style", kElectric, kTine80s),
    P("Tine Phase", "Electric Pianos", "Slow six-stage phaser over a lightly driven Rhodes-style tine piano: the 70s pop sound.", "tine,phaser,70s,pop,classic,rhodes,rhodes-style", kElectric, kTinePhase),
    P("Tine Funk Phaser", "Electric Pianos", "Barking Rhodes-style tines through a fast phaser for clavinet-like funk comping.", "tine,phaser,funk,bark,rhodes,rhodes-style", kElectric, kTineFunkPhase),
    P("Tine Chorus Ballad", "Electric Pianos", "Glassy bell Rhodes-style tines in a lush stereo chorus.", "tine,chorus,80s,ballad,bright,rhodes,rhodes-style", kElectric, kTineChorusBallad),
    P("Tine Neo Soul", "Electric Pianos", "Warm, round Rhodes-style tines with subtle chorus and slow stereo tremolo.", "tine,neo soul,chorus,warm,rnb,rhodes,rhodes-style", kElectric, kTineNeoSoul),
    P("Tine Rotary", "Electric Pianos", "Rhodes-style piano through a rotary speaker (mod wheel: slow/fast).", "tine,rotary,leslie,drive,rhodes,rhodes-style", kElectric, kTineRotary),
    P("Tine Space Echo", "Electric Pianos", "Rhodes-style piano with tape echo, chorus and a big room: spacey and dubby.", "tine,delay,echo,dub,ambient,rhodes,rhodes-style", kElectric, kTineSpaceEcho),
    P("Tine Lo-Fi", "Electric Pianos", "Dark, saturated Rhodes-style tines with a wobbly chorus: dusty beat tapes.", "tine,lofi,hip hop,warm,wobble,rhodes,rhodes-style", kElectric, kTineLoFi),
    P("Tine Dreamy", "Electric Pianos", "Bell Rhodes-style tines drifting in chorus, echo and a long hall.", "tine,ambient,chorus,delay,reverb,rhodes,rhodes-style", kElectric, kTineDreamy),
    P("Tine Fast Suitcase", "Electric Pianos", "Rhodes-style suitcase with deep, fast stereo vibrato.", "tine,tremolo,stereo,vintage,rhodes,rhodes-style", kElectric, kTineFastSuitcase),
    P("Tine Clean DI", "Electric Pianos", "Rhodes-style piano dry and mono, straight into the desk: a blank canvas.", "tine,dry,clean,studio,rhodes,rhodes-style", kElectric, kTineClean),
    P("Tine Jazz", "Electric Pianos", "Rhodes-style piano with soft tips and a touch of chorus for jazz voicings.", "tine,jazz,mellow,chorus,rhodes,rhodes-style", kElectric, kTineJazz),
    P("Tine Gospel Drive", "Electric Pianos", "Hard-driven barking Rhodes-style tines through a spinning rotor.", "tine,gospel,drive,rotary,bark,rhodes,rhodes-style,leslie", kElectric, kTineGospel),
    P("Reed Phaser", "Electric Pianos", "Wurlitzer-style reed piano through a phaser: 70s rock and soul.", "reed,phaser,70s,wurlitzer,wurli", kElectric, kReedPhaser),
    P("Reed Rotary", "Electric Pianos", "Overdriven Wurlitzer-style reeds through a fast rotary speaker.", "reed,rotary,drive,rock,wurlitzer,wurli,leslie", kElectric, kReedRotary),
    P("Reed Classic", "Electric Pianos", "Wurlitzer-style steel-reed electric piano with its nasal, singing tone.", "reed,classic,soul,pop,wurlitzer,wurli", kElectric, kReedClassic),
    P("Reed Growl", "Electric Pianos", "Wurlitzer-style reeds hit hard into an overdriven amp.", "reed,drive,rock,growl,wurlitzer,wurli", kElectric, kReedGrowl),
    P("Reed Tremolo", "Electric Pianos", "Wurlitzer-style reed piano through its built-in tremolo.", "reed,tremolo,vintage,wurlitzer,wurli", kElectric, kReedTremolo),
    P("Electric Grand", "Electric Pianos", "Strung piano with pickups instead of a soundboard: bright and tight.", "electric grand,pickup,80s,cp70,cp-70", kAcoustic, kElectricGrand),

    P("Full Organ", "Tonewheel Organs", "All drawbars out (888888888), fast rotor, a touch of drive.", "organ,full,rock,gospel,hammond,b3,leslie", kOrgan, kOrganFull),
    P("Jazz Percussion", "Tonewheel Organs", "888000000 with third-harmonic percussion and chorus.", "organ,jazz,percussion,hammond,b3,leslie", kOrgan, kOrganJazz),
    P("Gospel", "Tonewheel Organs", "888800008 with chorus and a spinning rotor.", "organ,gospel,church,soul,hammond,b3,leslie", kOrgan, kOrganGospel),
    P("Rock Overdrive", "Tonewheel Organs", "Gritty first three drawbars through a cooking preamp.", "organ,rock,drive,distortion,hammond,b3,leslie", kOrgan, kOrganRock),
    P("Blues Shuffle", "Tonewheel Organs", "888800000 with second-harmonic percussion.", "organ,blues,percussion,hammond,b3,leslie", kOrgan, kOrganBlues),
    P("Soul Chorus", "Tonewheel Organs", "888600000, chorus and fast rotor.", "organ,soul,chorus,rotary,hammond,b3,leslie", kOrgan, kOrganSoul),
    P("Ballad Organ", "Tonewheel Organs", "Soft 8' and 4' with chorus: a quiet pad.", "organ,soft,ballad,pad,hammond,b3,leslie", kOrgan, kOrganBallad),
    P("Reggae Bubble", "Tonewheel Organs", "Short percussive 8' for skank and bubble patterns.", "organ,reggae,percussion,dry,hammond,b3", kOrgan, kOrganReggae),
    P("Flute 8'", "Tonewheel Organs", "A single pure drawbar on a slow rotor.", "organ,flute,pure,soft,hammond,b3,leslie", kOrgan, kOrganFlute),
    P("Sub Pad", "Tonewheel Organs", "838000000 with vibrato: dark and wide.", "organ,pad,dark,hammond,b3,leslie", kOrgan, kOrganPad),
    P("Whistle", "Tonewheel Organs", "16' and 1' only: hollow and whistling.", "organ,thin,whistle,hammond,b3,leslie", kOrgan, kOrganWhistle),
    P("Modern Tonewheel", "Tonewheel Organs", "Clean modern tonewheel clone: low leakage, soft percussion.", "organ,modern,clean,percussion,hammond,b3,leslie", kOrgan, kOrganModern),
    P("Chapel", "Tonewheel Organs", "Stationary speaker, light vibrato, stone room.", "organ,church,reverb,classical,hammond,b3", kOrgan, kOrganChurch),

    P("Combo Organ", "Combo & Pipe Organs", "Bright transistor buzz with vibrato: 60s garage and surf.", "organ,combo,transistor,farfisa,vox,60s", kOrgan, kComboBright),
    P("Soft Combo", "Combo & Pipe Organs", "Mellow reedy transistor organ.", "organ,combo,transistor,farfisa,vox,soft", kOrgan, kComboSoft),
    P("Garage Combo", "Combo & Pipe Organs", "Driven and rude.", "organ,combo,transistor,vox,drive,rock", kOrgan, kComboGarage),
    P("Church Principal", "Combo & Pipe Organs", "8' and 4' principals in a stone nave.", "organ,pipe,church,classical,bach", kOrgan, kPipePrincipal),
    P("Full Pipe", "Combo & Pipe Organs", "Full registration in a long reverberant space.", "organ,pipe,church,classical,full", kOrgan, kPipeFull),
    P("Pipe Flute", "Combo & Pipe Organs", "A single soft flute stop, with a breathy chiff.", "organ,pipe,flute,soft,classical", kOrgan, kPipeFlute),
    P("Warm Pad", "Synthesizers", "Slow, wide and soft: a bed under anything.", "synth,pad,warm,soft,ambient", kSynth, kSynthWarmPad),
    P("Analog Strings", "Synthesizers", "String-machine ensemble with slow vibrato.", "synth,strings,ensemble,pad", kSynth, kSynthStrings),
    P("Brass Stabs", "Synthesizers", "Bright attack that opens with velocity.", "synth,brass,stab,bright", kSynth, kSynthBrass),
    P("Choir Pad", "Synthesizers", "Breathy vowel-like voices.", "synth,choir,vocal,pad,ambient", kSynth, kSynthChoir),
    P("Sub Bass", "Synthesizers", "Round and heavy, with a sub-octave.", "synth,bass,sub,dark", kSynth, kSynthBass),
    P("Unison Lead", "Synthesizers", "Three detuned saws with echo.", "synth,lead,solo,bright", kSynth, kSynthLead),
    P("Glass Keys", "Synthesizers", "Pure sine octaves that ring and fade.", "synth,keys,bell,glass,soft", kSynth, kSynthGlass),
    P("Slow Sweep", "Synthesizers", "A resonant filter opening over seconds.", "synth,pad,sweep,evolving,ambient", kSynth, kSynthSweep),

    P("Stadium Brass", "Poly Synths", "Big two-saw brass that blooms as it opens.", "synth,brass,poly,80s,big", kSynth, kSyStadiumBrass),
    P("Fanfare", "Poly Synths", "A slower, rounder brass section with a heavy filter.", "synth,brass,poly,warm", kSynth, kSyFanfare),
    P("Power Stabs", "Poly Synths", "Short, hard and punchy: made for rhythm.", "synth,brass,stab,rhythm,bright", kSynth, kSyPowerStabs),
    P("Hollow Poly", "Poly Synths", "A hollow pulse pad that moves by itself.", "synth,pad,pulse,pwm,warm", kSynth, kSyHollowPoly),
    P("Silk Strings", "Poly Synths", "Slow pulse strings; the vibrato arrives on its own.", "synth,strings,ensemble,pwm,pad", kSynth, kSySilkStrings),
    P("Velvet Pad", "Poly Synths", "Dark and heavy: a four-pole filter almost closed.", "synth,pad,dark,warm,soft", kSynth, kSyVelvetPad),
    P("Night Air", "Poly Synths", "A notched pad with breath in it, turning slowly.", "synth,pad,notch,air,ambient", kSynth, kSyNightAir),
    P("Vowel Pad", "Poly Synths", "A band-pass that drifts between vowels.", "synth,pad,vocal,band,evolving", kSynth, kSyVowelPad),
    P("Worn Cassette", "Poly Synths", "Every key a little out, wandering: warm and tired.", "synth,pad,lofi,vintage,keys", kSynth, kSyWornCassette),
    P("Polar Sweep", "Poly Synths", "Pulse waves under a filter that takes its time.", "synth,pad,sweep,pwm,evolving", kSynth, kSyPolarSweep),
    P("Poly Bells", "Poly Synths", "Osc 2 rings Osc 1: clear, slightly clanging bells.", "synth,bell,polymod,fm,keys", kSynth, kSyPolyBells),
    P("Clang Keys", "Poly Synths", "Hard, metallic keys that soften as they ring.", "synth,keys,bell,polymod,fm,metallic", kSynth, kSyClangKeys),
    P("Poly Keys", "Poly Synths", "Round, plucky chords: the sound of a thousand bridges.", "synth,keys,pluck,poly,80s", kSynth, kSyPolyKeys),
    P("Soft Mallet", "Poly Synths", "A filtered triangle with a gentle wooden knock.", "synth,keys,mallet,soft,warm", kSynth, kSySoftMallet),
    P("Nasal Clav", "Poly Synths", "Thin pulse through a high-pass: funky and biting.", "synth,keys,clav,funk,pluck", kSynth, kSyNasalClav),
    P("Random Rain", "Poly Synths", "Sample and hold drips through a resonant filter.", "synth,random,sequence,sh,texture", kSynth, kSyRandomRain),
    P("Tidal Pulse", "Poly Synths", "A square LFO opens and shuts the filter in time.", "synth,rhythm,gate,pad,pulse", kSynth, kSyTidalPulse),
    P("Cathedral Pad", "Poly Synths", "Enormous, slow and bright at the top.", "synth,pad,big,ambient,reverb", kSynth, kSyCathedralPad),

    P("Rubber Bass", "Bass & Leads", "Bouncy and round, with a touch of glide.", "synth,bass,mono,funk,round", kSynth, kSyRubberBass),
    P("Round Mono", "Bass & Leads", "A plain, solid, warm bass for everything.", "synth,bass,mono,warm,classic", kSynth, kSyRoundMono),
    P("Pluck Bass", "Bass & Leads", "Quick filter snap with a short tail.", "synth,bass,pluck,funk,short", kSynth, kSyPluckBass),
    P("Driven Bass", "Bass & Leads", "Pushed hard into the filter: thick and rude.", "synth,bass,drive,rock,aggressive", kSynth, kSyDrivenBass),
    P("Slide Bass", "Bass & Leads", "Legato notes slide; a gap restarts the note.", "synth,bass,legato,glide,acid", kSynth, kSySlideBass),
    P("Sync Lead", "Bass & Leads", "Tearing sync that settles as the note holds.", "synth,lead,sync,solo,bright", kSynth, kSySyncLead),
    P("Sync Sweep", "Bass & Leads", "Slow rising sync, as the note swells.", "synth,lead,sync,sweep,solo", kSynth, kSySyncSweep),
    P("Singing Lead", "Bass & Leads", "Legato with glide and vibrato that comes in late.", "synth,lead,legato,glide,solo", kSynth, kSySingingLead),
    P("Square Solo", "Bass & Leads", "A narrow pulse with a hint of breath.", "synth,lead,square,pulse,solo", kSynth, kSySquareSolo),
    P("Whistle", "Bass & Leads", "Soft sine and triangle; a pure, late vibrato.", "synth,lead,soft,whistle,flute", kSynth, kSyWhistle),
    P("Growl Lead", "Bass & Leads", "Osc 2 shakes the filter: a snarling, vocal edge.", "synth,lead,growl,polymod,aggressive", kSynth, kSyGrowlLead),
    P("Wide Glide", "Bass & Leads", "Three detuned saws that bend into every note.", "synth,lead,glide,unison,big", kSynth, kSyWideGlide),
    P("Stardust", "Particles", "Sparse bell glints rising into a long room.", "particles,granular,bell,ambient,sparkle", kParticles, kPartStardust),
    P("Frozen Bells", "Particles", "Long slow bell grains that hang in the air.", "particles,granular,bell,ambient", kParticles, kPartBells),
    P("Glass Rain", "Particles", "Dense, fast glass particles across the stereo field.", "particles,granular,glass,bright", kParticles, kPartGlassRain),
    P("Breath Cloud", "Particles", "Pitched air that swells and hangs.", "particles,granular,air,breath,pad", kParticles, kPartBreath),
    P("Deep Drift", "Particles", "Slow sine grains blooming over seconds.", "particles,granular,sine,pad,ambient", kParticles, kPartDrift),
    P("Shimmer Haze", "Particles", "A reedy cloud with octave sparkle.", "particles,granular,shimmer,pad", kParticles, kPartHaze),
    P("Fireflies", "Particles", "Short sine sparks, drifting everywhere.", "particles,granular,sine,sparkle,sparse", kParticles, kPartFireflies),
    P("Snowfall", "Particles", "Slow glass flakes that settle into a long room.", "particles,granular,glass,ambient,winter", kParticles, kPartSnowfall),
    P("Ice Cavern", "Particles", "Clear glass with echoes that never quite stop.", "particles,granular,glass,echo,cinematic", kParticles, kPartIceCavern),
    P("Aurora", "Particles", "A reedy curtain that rises over seconds and moves.", "particles,granular,reed,pad,evolving", kParticles, kPartAurora),
    P("Dust Motes", "Particles", "Tiny breaths at scattered pitches, barely there.", "particles,granular,air,texture,sparse", kParticles, kPartDustMotes),
    P("Comet Tail", "Particles", "A bright strike with a long, climbing tail of echoes.", "particles,granular,bell,echo,shimmer", kParticles, kPartComet),
    P("Slow Tide", "Particles", "Sine grains that swell and recede like breathing.", "particles,granular,sine,pad,evolving", kParticles, kPartTide),
    P("Swarm", "Particles", "Very dense, very short: an insect-like buzz around each note.", "particles,granular,reed,texture,dark", kParticles, kPartSwarm),
    P("Lantern Glow", "Particles", "A warm, steady sine pad with a gentle flicker.", "particles,granular,sine,pad,warm", kParticles, kPartLantern),
    P("Prism", "Particles", "Every grain jumps octaves: pure sparkle.", "particles,granular,bell,shimmer,bright", kParticles, kPartPrism),
    P("Whisper Field", "Particles", "Wide pitched air, like distant voices.", "particles,granular,air,pad,dark", kParticles, kPartWhisper),
    P("Scattered Bells", "Particles", "Bell grains flung across a whole octave each way, with echo.", "particles,granular,bell,random,texture", kParticles, kPartScatter),
    P("Moon Glass", "Particles", "The longest grains: glass tones that hang for seconds.", "particles,granular,glass,ambient,slow", kParticles, kPartMoonGlass),
    P("Candlelight", "Particles", "Small, dry and close: a quiet flicker of sine.", "particles,granular,sine,intimate,dry", kParticles, kPartCandle),
    L("Grand & Warm Pad", "A concert grand with a soft pad underneath. Morph blends them.", "layer,piano,pad", kAcoustic, "Concert Grand", kNoChange, kAddPad),
    L("Hall & Strings", "Concert hall piano with a string ensemble.", "layer,piano,strings", kAcoustic, "Concert Hall", kNoChange, kAddStrings),
    L("Grand & Choir", "Piano with a breathy choir.", "layer,piano,choir", kAcoustic, "Concert Grand", kNoChange, kAddChoir),
    L("Cinematic Particles", "Cinematic grand with glints of light above it.", "layer,piano,particles,film", kAcoustic, "Cinematic Grand", kNoChange, kAddStardust),
    L("Dream Stack", "Dream Hall over a shimmering haze.", "layer,piano,particles,ambient", kAcoustic, "Dream Hall", kNoChange, kAddHaze),
    L("Felt & Rain", "Felt piano by a rainy window.", "layer,felt,rain,ambience,sleep", kAcoustic, "Felt Piano", kRain, std::span<const PresetLayer>{}),
    L("Rainy Evening", "Ambient felt, a faint pad and soft rain.", "layer,felt,rain,pad,ambience,sleep", kAcoustic, "Ambient Felt", kRainSoft, kAddPadSoft),
    L("Felt & Frozen Bells", "Quiet felt piano with slow bells hanging above it.", "layer,felt,bell,particles,ambient", kAcoustic, "Ambient Felt", kNoChange, kAddBells),
    L("Lullaby Room", "A soft upright sound in a quiet room.", "layer,lullaby,room,ambience,sleep", kAcoustic, "Lullaby", kRoomTone, std::span<const PresetLayer>{}),
    L("Harpsichord & Strings", "Continuo: harpsichord with a string pad.", "layer,baroque,strings", kAcoustic, "Harpsichord 8'", kNoChange, kAddStrings),
    L("Lo-Fi Keys", "Worn tines on a dusty record.", "layer,electric,lofi,vinyl,ambience", kElectric, "Tine Lo-Fi", kVinyl, std::span<const PresetLayer>{}),
    L("Tine & Pad", "Chorused tines over a pad: the 80s ballad.", "layer,electric,rhodes,pad,80s", kElectric, "Tine Chorus Ballad", kNoChange, kAddPad),
    L("Tine & Strings", "Tines with a string ensemble.", "layer,electric,rhodes,strings", kElectric, "Tine Stage", kNoChange, kAddStrings),
    L("Reed & Organ", "Reed electric piano with a quiet organ behind it.", "layer,electric,wurlitzer,organ", kElectric, "Reed Classic", kNoChange, kAddBallad),
    L("Gospel Stack", "Bright grand doubled by a gospel organ.", "layer,piano,organ,gospel,hammond", kAcoustic, "Concert Grand Bright", kNoChange, kAddGospel),
    L("Organ & Brass", "Full organ with synth brass on top.", "layer,organ,brass,hammond", kOrgan, "Full Organ", kNoChange, kAddBrass),
    L("Grand & Silk", "Concert grand with slow pulse strings. Morph blends them.", "layer,piano,strings,synth", kAcoustic, "Concert Grand", kNoChange, kAddSilk),
    L("Felt & Velvet", "Felt piano on a dark, heavy pad.", "layer,felt,pad,synth,ambient", kAcoustic, "Felt Piano", kNoChange, kAddVelvet),
    L("Brass & Grand", "Bright grand doubled by big synth brass.", "layer,piano,brass,synth,80s", kAcoustic, "Concert Grand Bright", kNoChange, kAddPolyBrass),
    L("Tine & Poly", "Electric piano with plucky poly keys on top.", "layer,electric,rhodes,synth,80s", kElectric, "Tine Stage", kNoChange, kAddPolyKeys),
    L("Bass & Poly Keys", "Round bass on the left, poly keys on the right.", "split,bass,synth,keys", kSynth, "Poly Keys", kNoChange, kSplitRoundBass),
    L("Bass & Lead", "Rubber bass on the left, a singing lead on the right.", "split,bass,lead,synth", kSynth, "Singing Lead", kNoChange, kSplitRubberBass),
    L("Neo Soul Split", "Tines on the right, gospel organ on the left.", "split,electric,rhodes,organ,soul", kElectric, "Tine Neo Soul", kNoChange, kSplitOrgan),
    L("Bass & Tines", "Sub bass under B2, tines above.", "split,electric,bass", kElectric, "Tine Stage", kNoChange, kSplitBass),
    L("Piano & Lead", "Grand on the left, a solo lead on the right.", "split,piano,lead", kSynth, "Unison Lead", kNoChange, kSplitPiano),
    L("Jazz Trio", "Piano with a bass line under your left hand.", "pedal,piano,bass,jazz", kAcoustic, "Jazz Club", kNoChange, kPedalBass),
    L("Cathedral Pedals", "Church principals with full pipes on the bass notes.", "pedal,organ,pipe,church", kOrgan, "Church Principal", kNoChange, kPedalOrgan),
    L("Ocean Drift", "A pad and slow sine grains over breaking waves.", "layer,pad,particles,ocean,ambience", kSynth, "Warm Pad", kOcean, kAddDrift),
    L("Wind Chimes", "Glass keys and particles in the wind.", "layer,glass,particles,wind,ambience", kSynth, "Glass Keys", kWind, kAddGlassRain),
    L("Storm Window", "Felt piano with a storm outside, which steps back when you play.", "layer,felt,storm,rain,thunder,ambience", kAcoustic, "Felt Piano", kStormy, std::span<const PresetLayer>{}),
    L("Forest Morning", "Soft felt piano among birds and leaves.", "layer,felt,forest,birds,ambience", kAcoustic, "Lullaby", kForest, std::span<const PresetLayer>{}),
    L("Fireside", "An old upright by the fire, with rain on the window.", "layer,upright,fire,rain,ambience", kAcoustic, "Parlour Upright", kFireAndRain, std::span<const PresetLayer>{}),
    L("Summer Night", "Mellow tines and crickets.", "layer,electric,rhodes,night,crickets,ambience", kElectric, "Tine Mellow", kSummerNight, std::span<const PresetLayer>{}),
    L("Late Night Cafe", "Jazz piano in the corner of a quiet cafe.", "layer,piano,jazz,cafe,ambience", kAcoustic, "Jazz Club", kCafe, std::span<const PresetLayer>{}),
    L("City Rain", "Lo-fi tines over traffic in the rain.", "layer,electric,lofi,city,rain,ambience", kElectric, "Tine Lo-Fi", kCityRain, std::span<const PresetLayer>{}),
    L("Cave Bells", "Frozen bells over slow drips in the dark.", "layer,particles,bell,cave,ambience", kParticles, "Frozen Bells", kCave, std::span<const PresetLayer>{}),
    L("Mountain Stream", "Harp-like glass keys by running water.", "layer,glass,stream,forest,ambience", kSynth, "Glass Keys", kStream, std::span<const PresetLayer>{}),
    P("Anechoic", "Studio Tools", "Strings and soundboard only: no room, no mechanical noise.", "dry,analysis,reference", kAcoustic, kAnechoic),
    P("Dry Strings", "Studio Tools", "Bare string vibration without soundboard or room.", "dry,strings,analysis", kAcoustic, kDryStrings),
});
#undef P
// clang-format on

}  // namespace

std::span<const Preset> factoryPresets() noexcept { return kPresets; }

int32_t findPreset(const char* name) noexcept {
    for (size_t i = 0; i < kPresets.size(); ++i) {
        if (std::strcmp(kPresets[i].name, name) == 0) return static_cast<int32_t>(i);
    }
    return -1;
}

bool applyPreset(ParameterStore& store, int32_t index) noexcept {
    if (index < 0 || index >= static_cast<int32_t>(kPresets.size())) return false;
    const Preset& preset = kPresets[static_cast<size_t>(index)];
    // Assemble the preset off to the side, then change only what differs, instrument first. The
    // audio thread may read the store at any moment, and must never see the transient "all
    // defaults" state: it would switch instruments for a block and cut the outgoing sound.
    ParameterStore next;
    next.set(ParamId::Instrument, static_cast<float>(preset.instrument));
    const int32_t base = preset.base != nullptr ? findPreset(preset.base) : -1;
    if (base >= 0) {
        for (const PresetValue& v : kPresets[static_cast<size_t>(base)].values) {
            const int32_t p = findParam(v.paramId);
            if (p >= 0) next.set(static_cast<ParamId>(p), v.value);
        }
    }
    for (const PresetValue& v : preset.values) {
        const int32_t p = findParam(v.paramId);
        if (p >= 0) next.set(static_cast<ParamId>(p), v.value);
    }
    store.set(ParamId::Instrument, next.get(ParamId::Instrument));
    store.copyChangedFrom(next);
    return true;
}

}  // namespace hk

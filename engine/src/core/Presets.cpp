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
 *   Bass & Leads, Arps & Motion, Mallets & Plucked, Reed Synths,
 *   Particles, Layers & Splits, Style Sets, Studio Tools.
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
constexpr int32_t kModal = HK_INSTRUMENT_MODAL;
constexpr int32_t kParticles = HK_INSTRUMENT_PARTICLES;
constexpr int32_t kGuitar = HK_INSTRUMENT_GUITAR;
constexpr int32_t kDrums = HK_INSTRUMENT_DRUMS;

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
// Fitted against a sampled studio grand (docs/CALIBRATION.md): a wider dynamic range than the
// concert grand, and a fuller bass.
// ---- Guitars --------------------------------------------------------------------------------------
constexpr auto kNylonCedar = std::to_array<V>({{"guitar_type", 0}, {"reverb_mix", 0.16f}, {"reverb_size", 0.35f}});
constexpr auto kNylonSpruce = std::to_array<V>({{"guitar_type", 1}, {"guitar_touch", 0.55f}, {"reverb_mix", 0.16f}, {"reverb_size", 0.35f}});
constexpr auto kNylonDolce = std::to_array<V>({{"guitar_type", 0}, {"guitar_position", 0.85f}, {"guitar_touch", 0.2f}, {"reverb_mix", 0.2f}, {"reverb_size", 0.4f}});
constexpr auto kNylonPonticello = std::to_array<V>({{"guitar_type", 1}, {"guitar_position", 0.05f}, {"guitar_touch", 0.75f}, {"reverb_mix", 0.16f}});
constexpr auto kNylonFlamenco = std::to_array<V>({{"guitar_type", 1}, {"guitar_position", 0.25f}, {"guitar_touch", 0.95f}, {"guitar_decay", 0.6f}, {"guitar_noise", 0.12f}, {"reverb_mix", 0.12f}, {"reverb_size", 0.25f}});
constexpr auto kNylonHall = std::to_array<V>({{"guitar_type", 1}, {"guitar_resonance", 0.144f}, {"reverb_mix", 0.34f}, {"reverb_size", 0.7f}, {"reverb_decay", 2.4f}, {"reverb_predelay", 18}});
constexpr auto kNylonBossa = std::to_array<V>({{"guitar_type", 0}, {"guitar_position", 0.65f}, {"guitar_touch", 0.1f}, {"guitar_decay", 0.75f}, {"guitar_noise", 0.04f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.25f}});
constexpr auto kNylonClose = std::to_array<V>({{"guitar_type", 0}, {"guitar_noise", 0.14f}, {"guitar_resonance", 0.144f}, {"stereo_width", 1.2f}, {"reverb_mix", 0.06f}, {"reverb_size", 0.2f}, {"volume", -1.5f}});
constexpr auto kNylonPicked = std::to_array<V>({{"guitar_type", 0}, {"guitar_position", 0.55f}, {"arp_on", 1}, {"arp_mode", 0}, {"arp_rate", 3}, {"reverb_mix", 0.16f}, {"reverb_size", 0.35f}, {"volume", 2.5f}});
constexpr auto kNylonPiezo = std::to_array<V>({{"guitar_type", 1}, {"guitar_mic", 0.15f}, {"guitar_touch", 0.55f}, {"guitar_resonance", 0.048f}, {"fx_chorus", 0.2f}, {"reverb_mix", 0.18f}, {"reverb_size", 0.5f}, {"volume", 2}});
constexpr auto kNylonStrummed = std::to_array<V>({{"guitar_type", 0}, {"guitar_position", 0.6f}, {"guitar_touch", 0.35f}, {"strum_time", 30}, {"reverb_mix", 0.14f}, {"reverb_size", 0.3f}});
constexpr auto kDreadnought = std::to_array<V>({{"guitar_type", 4}, {"guitar_position", 0.45f}, {"guitar_touch", 0.6f}, {"guitar_resonance", 0.14f}, {"reverb_mix", 0.12f}});
constexpr auto kDreadnoughtStrum = std::to_array<V>({{"guitar_type", 4}, {"guitar_position", 0.55f}, {"guitar_touch", 0.7f}, {"guitar_resonance", 0.14f}, {"strum_time", 22}, {"reverb_mix", 0.14f}});
constexpr auto kAuditorium = std::to_array<V>({{"guitar_type", 5}, {"guitar_position", 0.4f}, {"guitar_touch", 0.55f}, {"guitar_resonance", 0.12f}, {"reverb_mix", 0.12f}});
constexpr auto kAuditoriumFingers = std::to_array<V>({{"guitar_type", 5}, {"guitar_position", 0.5f}, {"guitar_touch", 0.35f}, {"guitar_noise", 0.09f}, {"guitar_resonance", 0.12f}, {"reverb_mix", 0.16f}});
constexpr auto kArchtopComp = std::to_array<V>({{"guitar_type", 6}, {"guitar_position", 0.55f}, {"guitar_touch", 0.5f}, {"guitar_resonance", 0.03f}, {"reverb_mix", 0.1f}});
constexpr auto kArchtopWarm = std::to_array<V>({{"guitar_type", 6}, {"guitar_position", 0.8f}, {"guitar_touch", 0.25f}, {"guitar_resonance", 0.03f}, {"guitar_air", 0.35f}, {"reverb_mix", 0.14f}});
constexpr auto kSingleCoilClean = std::to_array<V>({{"guitar_type", 7}, {"guitar_position", 0.45f}, {"guitar_touch", 0.6f}, {"guitar_resonance", 0.02f}, {"reverb_mix", 0.1f}});
constexpr auto kSingleCoilFunk = std::to_array<V>({{"guitar_type", 7}, {"guitar_position", 0.2f}, {"guitar_touch", 0.75f}, {"guitar_stop", 0.04f}, {"guitar_resonance", 0.0f}, {"reverb_mix", 0.05f}});
constexpr auto kHumbuckerBlues = std::to_array<V>({{"guitar_type", 8}, {"guitar_position", 0.4f}, {"guitar_touch", 0.6f}, {"guitar_drive", 0.25f}, {"guitar_resonance", 0.02f}, {"reverb_mix", 0.14f}});
constexpr auto kHumbuckerCrunch = std::to_array<V>({{"guitar_type", 8}, {"guitar_position", 0.3f}, {"guitar_touch", 0.75f}, {"guitar_drive", 0.6f}, {"guitar_resonance", 0.0f}, {"reverb_mix", 0.1f}});

constexpr auto kUprightWalking = std::to_array<V>({{"guitar_type", 2}, {"guitar_position", 0.45f}, {"guitar_touch", 0.12f}, {"guitar_body", 0.9f}, {"guitar_knock", 0.55f}, {"guitar_noise", 0.06f}, {"guitar_resonance", 0.05f}, {"reverb_mix", 0.12f}});
constexpr auto kUprightGut = std::to_array<V>({{"guitar_type", 2}, {"guitar_position", 0.6f}, {"guitar_touch", 0.0f}, {"guitar_bass_tone", 0.12f}, {"guitar_decay", 0.55f}, {"guitar_bass_ring", 0.3f}, {"guitar_body", 1}, {"guitar_knock", 0.85f}, {"guitar_air", 0.25f}, {"guitar_noise", 0.04f}, {"reverb_mix", 0.1f}});
constexpr auto kUprightBright = std::to_array<V>({{"guitar_type", 2}, {"guitar_position", 0.18f}, {"guitar_touch", 0.55f}, {"guitar_stretch", 0.6f}, {"guitar_bass_tone", 0.85f}, {"guitar_mic", 0.45f}, {"guitar_air", 0.7f}, {"guitar_noise", 0.16f}, {"guitar_knock", 0.4f}, {"reverb_mix", 0.08f}, {"volume", 6}});
constexpr auto kUprightBallad = std::to_array<V>({{"guitar_type", 2}, {"guitar_position", 0.65f}, {"guitar_touch", 0.05f}, {"guitar_bass_tone", 0.35f}, {"guitar_decay", 1.8f}, {"guitar_bass_ring", 0.65f}, {"guitar_air", 0.4f}, {"guitar_knock", 0.3f}, {"guitar_resonance", 0.1f}, {"guitar_stop", 0.2f}, {"reverb_mix", 0.28f}});
constexpr auto kElectricFinger = std::to_array<V>({{"guitar_type", 3}, {"guitar_position", 0.4f}, {"guitar_touch", 0.3f}, {"guitar_bass_tone", 0.55f}, {"guitar_knock", 0.2f}, {"guitar_resonance", 0.02f}, {"reverb_mix", 0.05f}});
constexpr auto kElectricFlat = std::to_array<V>({{"guitar_type", 3}, {"guitar_position", 0.6f}, {"guitar_touch", 0.05f}, {"guitar_bass_ring", 0.2f}, {"guitar_bass_tone", 0.12f}, {"guitar_decay", 0.55f}, {"guitar_stop", 0.05f}, {"guitar_knock", 0.3f}, {"guitar_resonance", 0.0f}, {"reverb_mix", 0.04f}});
constexpr auto kElectricPicked = std::to_array<V>({{"guitar_type", 3}, {"guitar_position", 0.15f}, {"guitar_touch", 0.95f}, {"guitar_noise", 0.12f}, {"guitar_bass_tone", 0.85f}, {"guitar_bass_ring", 0.7f}, {"guitar_drive", 0.25f}, {"guitar_knock", 0.5f}, {"guitar_resonance", 0.02f}, {"reverb_mix", 0.05f}, {"volume", -1.5f}});
constexpr auto kElectricDirect = std::to_array<V>({{"guitar_type", 3}, {"guitar_position", 0.35f}, {"guitar_touch", 0.3f}, {"guitar_mic", 0.0f}, {"guitar_bass_tone", 0.5f}, {"guitar_resonance", 0.02f}, {"reverb_mix", 0.0f}});

constexpr auto kKitBrushes = std::to_array<V>({{"volume", 3.5f}, {"drum_kit", 0}, {"reverb_mix", 0.1f}});
constexpr auto kKitClubBrushes = std::to_array<V>({{"volume", 3}, {"drum_kit", 0}, {"drum_ring", 1.3f}, {"drum_hardness", 0.35f}, {"reverb_mix", 0.22f}});
constexpr auto kKitBebop = std::to_array<V>({{"volume", 3}, {"drum_kit", 1}, {"drum_hardness", 0.4f}, {"reverb_mix", 0.1f}});
constexpr auto kKitStudio = std::to_array<V>({{"volume", 3.5f}, {"drum_kit", 2}, {"reverb_mix", 0.08f}});
constexpr auto kKitRock = std::to_array<V>({{"volume", 2.5f}, {"drum_kit", 3}, {"drum_hardness", 0.75f}, {"reverb_mix", 0.18f}});
constexpr auto kKitBigRoom = std::to_array<V>({{"volume", 1.5f}, {"drum_kit", 3}, {"drum_ring", 1.3f}, {"drum_hardness", 0.65f}, {"reverb_mix", 0.32f}});
constexpr auto kKitFunk = std::to_array<V>({{"volume", 5}, {"drum_kit", 4}, {"drum_hardness", 0.7f}, {"drum_wires", 0.5f}, {"reverb_mix", 0.04f}});
constexpr auto kKitVintage = std::to_array<V>({{"volume", 2}, {"drum_kit", 5}, {"drum_hardness", 0.3f}, {"reverb_mix", 0.14f}});
constexpr auto kMidnightGrand = std::to_array<V>({{"hammer_hardness", 0.45f}, {"hammer_hardening", 0.7f}, {"velocity_curve", 1.15f}, {"eq_low", 3}, {"tone", 0.75f}, {"reverb_mix", 0.18f}, {"reverb_size", 0.4f}, {"reverb_decay", 1.6f}});
// The same fit for felt: Felt Piano's treble is far quieter and darker than a sampled felt grand.
constexpr auto kMidnightFelt = std::to_array<V>({{"case_wood", -0.4f}, {"board_fullness", 0.65f}, {"hammer_hardness", 0.4f}, {"hammer_hardening", 0.1f}, {"hammer_mass", 1.5f}, {"velocity_curve", 1.15f}, {"mechanical_noise", 0.65f}, {"hammer_knock", 0.55f}, {"damper_strength", 0.6f}, {"tone", -2}, {"eq_low", 3}, {"reverb_mix", 0.18f}, {"reverb_size", 0.4f}, {"reverb_decay", 1.6f}});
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
constexpr std::array kParlour = std::to_array<V>({{"case_level", 0.36f}, {"case_ring", 0.6f}, {"case_wood", -0.3f}, {"board_fullness", 0.35f}, {"piano_size", 1.25f}, {"inharmonicity", 1.3f}, {"bridge_coupling", 1.6f}, {"sustain", 0.6f}, {"strike_point", 1.15f}, {"soundboard_resonance", 0.7f}, {"soundboard_brightness", -0.3f}, {"stereo_width", 0.5f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.2f}, {"reverb_decay", 0.9f}, {"volume", 12}});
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
constexpr std::array kTineRotary = std::to_array<V>({{"fx_rotary", 1.0f}, {"rotary_speed", 0.0f}, {"ep_drive", 0.3f}, {"ep_pickup_proximity", 0.6f}, {"reverb_mix", 0.14f}, {"volume", -1}});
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
constexpr auto kOrganBallad = organ("008800000", std::to_array<V>({{"vibrato_mode", 5.0f}, {"key_click", 0.2f}, {"organ_tone", 0.45f}, {"reverb_mix", 0.25f}, {"volume", 5}}));
constexpr auto kOrganSoul = organ("888600000", std::to_array<V>({{"vibrato_mode", 6.0f}, {"rotary_speed", 1.0f}, {"organ_drive", 0.35f}, {"volume", -3.0f}}));
constexpr auto kOrganReggae = organ("008000000", std::to_array<V>({{"perc_on", 1.0f}, {"perc_harmonic", 1.0f}, {"perc_decay", 0.0f}, {"rotary_mix", 0.0f}, {"key_click", 0.3f}, {"volume", 2.3f}}));
constexpr auto kOrganFlute = organ("008000000", std::to_array<V>({{"key_click", 0.25f}, {"leakage", 0.15f}, {"rotary_speed", 0.0f}, {"reverb_mix", 0.22f}, {"volume", 3.5f}}));
constexpr auto kOrganPad = organ("838000000", std::to_array<V>({{"vibrato_mode", 3.0f}, {"key_click", 0.1f}, {"organ_tone", 0.4f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}}));
constexpr auto kOrganWhistle = organ("800000008", std::to_array<V>({{"rotary_speed", 1.0f}, {"key_click", 0.5f}, {"volume", 1.5f}}));
constexpr auto kOrganModern = organ("888500000", std::to_array<V>({{"leakage", 0.05f}, {"key_click", 0.3f}, {"perc_on", 1.0f}, {"perc_volume", 1.0f}, {"vibrato_mode", 6.0f}, {"organ_drive", 0.15f}}));
constexpr auto kOrganChurch = organ("868868868", std::to_array<V>({{"rotary_mix", 0.0f}, {"vibrato_mode", 2.0f}, {"key_click", 0.15f}, {"reverb_mix", 0.45f}, {"reverb_size", 1.0f}, {"reverb_decay", 4.5f}, {"volume", -5.0f}}));

// ---- Combo & Pipe Organs ------------------------------------------------------------------------------

constexpr auto kComboBright = organ("808080800", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 2}, {"organ_tone", 0.8f}, {"reverb_mix", 0.15f}}));
constexpr auto kComboSoft = organ("008800000", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 1}, {"organ_tone", 0.45f}, {"reverb_mix", 0.2f}, {"volume", 3.5f}}));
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
constexpr auto kSyPluckBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_wave1", 1}, {"synth_wave2", 0}, {"synth_pulse_width", 0.3f}, {"synth_osc2_semitones", -12}, {"synth_cutoff", 420}, {"synth_resonance", 0.32f}, {"synth_filter_env", 0.48f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.14f}, {"synth_filter_sustain", 0.12f}, {"synth_attack", 0.001f}, {"synth_decay", 0.5f}, {"synth_sustain", 0.62f}, {"synth_release", 0.08f}, {"reverb_mix", 0.03f}, {"volume", 8}});
constexpr auto kSyDrivenBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_wave2", 1}, {"synth_osc2_semitones", -12}, {"synth_detune", 9}, {"synth_cutoff", 520}, {"synth_resonance", 0.3f}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.25f}, {"synth_drive", 0.65f}, {"synth_attack", 0.002f}, {"synth_sustain", 0.9f}, {"synth_release", 0.1f}, {"reverb_mix", 0.05f}});
constexpr auto kSySlideBass = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_filter_type", 1}, {"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_pulse_width", 0.5f}, {"synth_cutoff", 300}, {"synth_resonance", 0.62f}, {"synth_filter_env", 0.42f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.6f}, {"synth_sustain", 0.5f}, {"synth_release", 0.08f}, {"synth_glide", 0.09f}, {"reverb_mix", 0.04f}, {"volume", 5.5f}});
constexpr auto kSySyncLead = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_sync", 1}, {"synth_poly_env", 0.5f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.24f}, {"synth_filter_env", 0.25f}, {"synth_osc2_mix", 0.1f}, {"synth_detune", 0}, {"synth_cutoff", 3200}, {"synth_attack", 0.002f}, {"synth_sustain", 0.9f}, {"synth_release", 0.18f}, {"synth_glide", 0.015f}, {"fx_delay", 0.18f}, {"reverb_mix", 0.2f}, {"volume", 2}});
constexpr auto kSySyncSweep = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_sync", 1}, {"synth_poly_env", 0.38f}, {"synth_filter_attack", 1.4f}, {"synth_filter_decay", 2}, {"synth_filter_sustain", 0.6f}, {"synth_filter_env", 0.15f}, {"synth_osc2_mix", 0.15f}, {"synth_detune", 0}, {"synth_drive", 0.2f}, {"synth_cutoff", 2600}, {"synth_attack", 0.01f}, {"synth_sustain", 1}, {"synth_release", 0.3f}, {"synth_glide", 0.04f}, {"reverb_mix", 0.26f}});
constexpr auto kSySingingLead = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave2", 1}, {"synth_unison", 2}, {"synth_spread", 8}, {"synth_cutoff", 1700}, {"synth_resonance", 0.28f}, {"synth_filter_env", 0.25f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.02f}, {"synth_sustain", 0.95f}, {"synth_release", 0.25f}, {"synth_glide", 0.1f}, {"synth_vibrato", 0.2f}, {"synth_lfo_rate", 5.6f}, {"synth_lfo_delay", 0.7f}, {"fx_delay", 0.22f}, {"reverb_mix", 0.26f}, {"volume", 1.5f}});
constexpr auto kSySquareSolo = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_pulse_width", 0.28f}, {"synth_noise", 0.03f}, {"synth_filter_type", 1}, {"synth_cutoff", 1900}, {"synth_resonance", 0.2f}, {"synth_filter_env", 0.12f}, {"synth_attack", 0.012f}, {"synth_sustain", 0.9f}, {"synth_release", 0.16f}, {"synth_glide", 0.02f}, {"synth_vibrato", 0.12f}, {"synth_lfo_rate", 5.2f}, {"synth_lfo_delay", 0.5f}, {"reverb_mix", 0.2f}});
constexpr auto kSyWhistle = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 3}, {"synth_wave2", 2}, {"synth_osc2_mix", 0.15f}, {"synth_osc2_semitones", 12}, {"synth_detune", 0}, {"synth_noise", 0.03f}, {"synth_cutoff", 4000}, {"synth_filter_env", 0}, {"synth_attack", 0.05f}, {"synth_sustain", 1}, {"synth_release", 0.25f}, {"synth_glide", 0.06f}, {"synth_vibrato", 0.16f}, {"synth_lfo_rate", 5.4f}, {"synth_lfo_delay", 0.8f}, {"fx_delay", 0.2f}, {"reverb_mix", 0.32f}});
constexpr auto kSyGrowlLead = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_poly_dest", 2}, {"synth_poly_osc", 0.3f}, {"synth_poly_env", 0.2f}, {"synth_osc2_semitones", -12}, {"synth_filter_type", 1}, {"synth_cutoff", 800}, {"synth_resonance", 0.4f}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.4f}, {"synth_drive", 0.4f}, {"synth_attack", 0.005f}, {"synth_sustain", 0.9f}, {"synth_release", 0.15f}, {"synth_glide", 0.02f}, {"reverb_mix", 0.16f}});
constexpr auto kSyWideGlide = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_unison", 3}, {"synth_spread", 18}, {"synth_cutoff", 2200}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.45f}, {"synth_attack", 0.01f}, {"synth_sustain", 0.95f}, {"synth_release", 0.25f}, {"synth_glide", 0.22f}, {"fx_delay", 0.18f}, {"reverb_mix", 0.24f}, {"volume", 2}});

// Tempo and the playing tools: these patches are the way in, so the tools work from a preset.
constexpr auto kArpRunning = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 3}, {"arp_mode", 0}, {"arp_octaves", 2}, {"arp_gate", 0.45f}, {"synth_wave2", 1}, {"synth_filter_type", 1}, {"synth_cutoff", 620}, {"synth_resonance", 0.25f}, {"synth_filter_env", 0.4f}, {"synth_filter_decay", 0.18f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.3f}, {"synth_sustain", 0.4f}, {"synth_release", 0.15f}, {"synth_pan_spread", 0.5f}, {"fx_delay", 0.25f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.22f}, {"volume", 10}});
constexpr auto kArpCrystal = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 4}, {"arp_mode", 2}, {"arp_octaves", 3}, {"arp_gate", 0.35f}, {"synth_wave1", 3}, {"synth_wave2", 3}, {"synth_osc2_semitones", 12}, {"synth_osc2_mix", 0.4f}, {"synth_cutoff", 6000}, {"synth_filter_env", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.5f}, {"synth_sustain", 0}, {"synth_release", 0.4f}, {"synth_pan_spread", 0.8f}, {"fx_delay", 0.3f}, {"fx_delay_sync", 4}, {"reverb_mix", 0.4f}, {"volume", 7.5f}});
constexpr auto kArpRandom = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 3}, {"arp_mode", 3}, {"arp_octaves", 2}, {"arp_gate", 0.5f}, {"synth_filter_type", 1}, {"synth_cutoff", 1500}, {"synth_resonance", 0.45f}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.15f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.2f}, {"synth_sustain", 0.6f}, {"synth_release", 0.1f}, {"synth_pan_spread", 1}, {"fx_delay", 0.3f}, {"fx_delay_sync", 3}, {"reverb_mix", 0.3f}, {"volume", 12}});
constexpr auto kArpHeld = std::to_array<V>({{"arp_on", 1}, {"arp_hold", 1}, {"arp_rate", 1}, {"arp_mode", 0}, {"arp_octaves", 2}, {"arp_gate", 0.6f}, {"synth_wave1", 1}, {"synth_pulse_width", 0.35f}, {"synth_lfo_pulse", 0.3f}, {"synth_lfo_sync", 1}, {"synth_cutoff", 1100}, {"synth_filter_env", 0.2f}, {"synth_attack", 0.01f}, {"synth_decay", 0.6f}, {"synth_sustain", 0.5f}, {"synth_release", 0.4f}, {"reverb_mix", 0.35f}, {"volume", 5.5f}});
constexpr auto kArpPiano = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 1}, {"arp_mode", 2}, {"arp_octaves", 2}, {"arp_gate", 0.9f}, {"reverb_mix", 0.3f}});
constexpr auto kStrumKeys = std::to_array<V>({{"strum_time", 35}, {"synth_wave1", 2}, {"synth_wave2", 1}, {"synth_pulse_width", 0.2f}, {"synth_osc2_mix", 0.3f}, {"synth_cutoff", 1800}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.25f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 1.2f}, {"synth_sustain", 0}, {"synth_release", 0.5f}, {"reverb_mix", 0.3f}, {"volume", 11}});
constexpr auto kStrumHarp = std::to_array<V>({{"strum_time", 60}, {"excitation", 1.0f}, {"hammer_hardness", 0.35f}, {"inharmonicity", 0.5f}, {"string_hf_damping", 1.5f}, {"reverb_mix", 0.4f}, {"reverb_size", 0.6f}, {"volume", 0}});
constexpr auto kFollowRoot = std::to_array<V>({{"chord_follow", 1}, {"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_osc2_semitones", -12}, {"synth_sub", 0.3f}, {"synth_cutoff", 420}, {"synth_resonance", 0.12f}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.35f}, {"synth_filter_sustain", 0.3f}, {"synth_attack", 0.003f}, {"synth_sustain", 0.9f}, {"synth_release", 0.12f}, {"reverb_mix", 0.04f}, {"volume", 4.5f}});
constexpr auto kFollowWalk = std::to_array<V>({{"chord_follow", 3}, {"arp_on", 1}, {"arp_rate", 0}, {"arp_mode", 2}, {"arp_gate", 0.8f}, {"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_wave2", 1}, {"synth_cutoff", 380}, {"synth_resonance", 0.2f}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.2f}, {"synth_filter_sustain", 0.2f}, {"synth_attack", 0.003f}, {"synth_sustain", 0.8f}, {"synth_release", 0.1f}, {"reverb_mix", 0.04f}, {"volume", 6}});

// ---- Mallets & Plucked ------------------------------------------------------------------------------
constexpr auto kMoVibraphone = std::to_array<V>({{"modal_type", 0}, {"modal_hardness", 0.4f}, {"reverb_mix", 0.25f}, {"volume", -5.5f}});
constexpr auto kMoVibeswithMotor = std::to_array<V>({{"modal_type", 0}, {"modal_hardness", 0.35f}, {"modal_tremolo", 0.5f}, {"modal_tremolo_rate", 4.5f}, {"reverb_mix", 0.28f}});
constexpr auto kMoHardVibes = std::to_array<V>({{"modal_type", 0}, {"modal_hardness", 0.75f}, {"modal_noise", 0.3f}, {"reverb_mix", 0.2f}, {"volume", -5.5f}});
constexpr auto kMoConcertMarimba = std::to_array<V>({{"modal_type", 1}, {"modal_hardness", 0.45f}, {"modal_body", 0.7f}, {"reverb_mix", 0.3f}});
constexpr auto kMoSoftMarimba = std::to_array<V>({{"modal_type", 1}, {"modal_hardness", 0.25f}, {"modal_body", 0.8f}, {"modal_noise", 0.05f}, {"reverb_mix", 0.35f}});
constexpr auto kMoXylophone = std::to_array<V>({{"modal_type", 2}, {"modal_hardness", 0.7f}, {"modal_noise", 0.3f}, {"reverb_mix", 0.2f}, {"volume", 6}});
constexpr auto kMoGlockenspiel = std::to_array<V>({{"modal_type", 3}, {"modal_hardness", 0.6f}, {"reverb_mix", 0.3f}});
constexpr auto kMoCelesta = std::to_array<V>({{"modal_type", 4}, {"modal_hardness", 0.4f}, {"reverb_mix", 0.35f}});
constexpr auto kMoKalimba = std::to_array<V>({{"modal_type", 5}, {"modal_hardness", 0.5f}, {"modal_position", 0.4f}, {"modal_noise", 0.3f}, {"reverb_mix", 0.2f}});
constexpr auto kMoTubularBells = std::to_array<V>({{"modal_type", 6}, {"modal_hardness", 0.6f}, {"modal_decay", 1.2f}, {"reverb_mix", 0.45f}, {"reverb_size", 0.7f}, {"volume", -5}});
constexpr auto kMoConcertHarp = std::to_array<V>({{"modal_type", 7}, {"modal_hardness", 0.45f}, {"modal_position", 0.75f}, {"reverb_mix", 0.4f}, {"volume", -4.5f}});
constexpr auto kMoBrightHarp = std::to_array<V>({{"modal_type", 7}, {"modal_hardness", 0.7f}, {"modal_position", 0.25f}, {"reverb_mix", 0.35f}, {"volume", -4}});
constexpr auto kMoClavinet = std::to_array<V>({{"modal_type", 8}, {"modal_hardness", 0.7f}, {"modal_position", 0.2f}, {"modal_noise", 0.2f}, {"reverb_mix", 0.08f}});
constexpr auto kMoClavinetPhase = std::to_array<V>({{"modal_type", 8}, {"modal_hardness", 0.6f}, {"modal_position", 0.3f}, {"fx_phaser", 0.5f}, {"reverb_mix", 0.1f}});
constexpr auto kMoHammeredDulcimer = std::to_array<V>({{"modal_type", 9}, {"modal_hardness", 0.6f}, {"modal_position", 0.3f}, {"reverb_mix", 0.3f}, {"volume", -5}});
constexpr auto kMoCimbalom = std::to_array<V>({{"modal_type", 10}, {"modal_hardness", 0.45f}, {"modal_position", 0.35f}, {"reverb_mix", 0.25f}, {"volume", -5}});
constexpr auto kPartLive = std::to_array<V>({{"particle_source", 5}, {"particle_density", 40}, {"particle_size", 220}, {"particle_spread", 8}, {"particle_shimmer", 0.15f}, {"particle_scatter", 0.8f}, {"particle_bloom", 0.5f}, {"particle_fade", 2.5f}, {"particle_region", 1.5f}, {"reverb_mix", 0.4f}});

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
constexpr auto kAddVibes = std::to_array<PresetLayer>({{kCoupled, "Vibes with Motor", -5}});
constexpr auto kAddLive = std::to_array<PresetLayer>({{kCoupled, "Live Cloud", -3}});
constexpr auto kHandsBass = std::to_array<PresetLayer>({{kPedal, "Follow Bass", 0, 0, 0, 59}});
constexpr auto kHandsWalk = std::to_array<PresetLayer>({{kPedal, "Walking Follow", 0, 0, 0, 59}});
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
constexpr auto kSnow = std::to_array<V>({{"ambience_scene", 18}, {"ambience_level", 0.42f}, {"ambience_distance", 0.3f}, {"ambience_motion", 0.35f}, {"ambience_low_cut", 120}});
constexpr auto kTemple = std::to_array<V>({{"ambience_scene", 23}, {"ambience_level", 0.5f}, {"ambience_motion", 0.3f}, {"ambience_distance", 0.25f}, {"reverb_mix", 0.35f}, {"reverb_decay", 4}});
constexpr auto kPorch = std::to_array<V>({{"ambience_scene", 22}, {"ambience_scene2", 10}, {"ambience_blend", 0.4f}, {"ambience_level", 0.48f}, {"ambience_motion", 0.3f}});
constexpr auto kNightTrain = std::to_array<V>({{"ambience_scene", 24}, {"ambience_level", 0.5f}, {"ambience_distance", 0.35f}, {"ambience_low_cut", 80}, {"ambience_duck", 0.3f}});
constexpr auto kHarbour = std::to_array<V>({{"ambience_scene", 17}, {"ambience_level", 0.5f}, {"ambience_distance", 0.15f}, {"ambience_duck", 0.3f}});
constexpr auto kBeach = std::to_array<V>({{"ambience_scene", 16}, {"ambience_level", 0.48f}, {"ambience_distance", 0.2f}, {"ambience_width", 1.3f}, {"ambience_low_cut", 60}});
constexpr auto kJungle = std::to_array<V>({{"ambience_scene", 20}, {"ambience_level", 0.45f}, {"ambience_distance", 0.2f}, {"ambience_width", 1.3f}, {"ambience_drift", 0.3f}});
constexpr auto kDeepSea = std::to_array<V>({{"ambience_scene", 28}, {"ambience_level", 0.55f}, {"ambience_motion", 0.3f}, {"ambience_swell", 0.4f}, {"ambience_swell_time", 12}});
constexpr auto kDeepSpace = std::to_array<V>({{"ambience_scene", 29}, {"ambience_level", 0.55f}, {"ambience_drift", 0.5f}, {"ambience_swell", 0.35f}, {"ambience_swell_time", 16}});
constexpr auto kRadioDays = std::to_array<V>({{"ambience_scene", 27}, {"ambience_scene2", 5}, {"ambience_level", 0.38f}, {"ambience_motion", 0.25f}, {"ambience_low_cut", 200}, {"ambience_follow", 0.5f}});
constexpr auto kWaitingRoom = std::to_array<V>({{"ambience_scene", 26}, {"ambience_scene2", 4}, {"ambience_level", 0.5f}, {"ambience_blend", 0.4f}, {"ambience_motion", 0}});
constexpr auto kFrogPond = std::to_array<V>({{"ambience_scene", 21}, {"ambience_level", 0.48f}, {"ambience_distance", 0.25f}, {"ambience_width", 1.3f}});
constexpr auto kBeforeConcert = std::to_array<V>({{"ambience_scene", 30}, {"ambience_level", 0.45f}, {"ambience_distance", 0.3f}, {"ambience_duck", 0.85f}});
constexpr auto kLongFlight = std::to_array<V>({{"ambience_scene", 25}, {"ambience_level", 0.4f}, {"ambience_low_cut", 90}, {"ambience_duck", 0.5f}});
constexpr auto kStream = std::to_array<V>({{"ambience_scene", 7}, {"ambience_scene2", 9}, {"ambience_blend", 0.4f}, {"ambience_level", 0.45f}, {"ambience_distance", 0.2f}});

// ---- The larger library ---------------------------------------------------------------------------
constexpr auto kGPlayersBench = std::to_array<V>({{"mic_distance", -0.7f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.25f}, {"eq_low", 1}});
constexpr auto kGInsidetheLid = std::to_array<V>({{"mic_distance", -1}, {"reverb_mix", 0.06f}, {"reverb_size", 0.2f}, {"tone", 2}});
constexpr auto kGFifthRow = std::to_array<V>({{"mic_distance", 0.45f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}});
constexpr auto kGBackoftheHall = std::to_array<V>({{"mic_distance", 1}, {"reverb_mix", 0.45f}, {"reverb_size", 1}, {"reverb_decay", 3.4f}});
constexpr auto kGBassSideMic = std::to_array<V>({{"mic_distance", -0.4f}, {"mic_angle", -1}, {"reverb_mix", 0.14f}, {"tone", -1.5f}, {"eq_low", 2}, {"volume", -3.5f}});
constexpr auto kGTrebleSideMic = std::to_array<V>({{"mic_distance", -0.4f}, {"mic_angle", 1}, {"reverb_mix", 0.14f}, {"tone", 1.5f}, {"eq_low", -2}});
constexpr auto kGPlateGrand = std::to_array<V>({{"reverb_type", 1}, {"reverb_mix", 0.32f}, {"reverb_decay", 2.4f}, {"reverb_predelay", 20}});
constexpr auto kGChamberGrandRoom = std::to_array<V>({{"reverb_type", 2}, {"reverb_mix", 0.3f}, {"reverb_decay", 1.5f}, {"mic_distance", -0.2f}});
constexpr auto kGTapedGrand = std::to_array<V>({{"master_tape", 0.6f}, {"master_comp", 0.4f}, {"hammer_hardness", 0.42f}, {"reverb_type", 1}, {"reverb_mix", 0.2f}, {"tone", -1}});
constexpr auto kGCompressedPopGrand = std::to_array<V>({{"master_comp", 0.7f}, {"hammer_hardness", 0.66f}, {"tone", 2}, {"eq_low", -1}, {"reverb_mix", 0.14f}});
constexpr auto kGNineFootThunder = std::to_array<V>({{"string_length", 1.2f}, {"board_size", 1.3f}, {"board_power", 1.3f}, {"board_fullness", 0.75f}, {"hammer_mass", 1.3f}, {"reverb_mix", 0.28f}});
constexpr auto kGGlassTrebleGrand = std::to_array<V>({{"hammer_hardness", 0.72f}, {"board_fullness", 0.2f}, {"soundboard_brightness", 0.5f}, {"eq_high", 3.5f}, {"eq_low", -2}, {"reverb_mix", 0.24f}, {"volume", 4}});
constexpr auto kGVelvetHammers = std::to_array<V>({{"hammer_hardness", 0.14f}, {"hammer_hardening", 0.2f}, {"hammer_mass", 1.2f}, {"tone", -3}, {"reverb_mix", 0.26f}});
constexpr auto kGRecitalHall = std::to_array<V>({{"reverb_mix", 0.4f}, {"reverb_size", 0.65f}, {"reverb_decay", 2.8f}, {"reverb_predelay", 28}, {"mic_distance", 0.25f}});
constexpr auto kGCathedralGrand = std::to_array<V>({{"reverb_mix", 0.55f}, {"reverb_size", 1}, {"reverb_decay", 6}, {"mic_distance", 0.5f}});
constexpr auto kGRehearsalRoom = std::to_array<V>({{"reverb_mix", 0.05f}, {"reverb_size", 0.1f}, {"reverb_decay", 0.5f}, {"mic_distance", -0.5f}, {"tone", -0.75f}});
constexpr auto kGSparklingGrand = std::to_array<V>({{"hammer_hardness", 0.74f}, {"hammer_hardening", 0.7f}, {"strike_point", 0.9f}, {"eq_high", 1.5f}, {"reverb_mix", 0.18f}});
constexpr auto kGBroadBassGrand = std::to_array<V>({{"board_fullness", 0.8f}, {"case_level", 0.65f}, {"eq_low", 1.5f}, {"reverb_mix", 0.2f}, {"volume", 3.5f}});
constexpr auto kGLateNightGrand = std::to_array<V>({{"hammer_hardness", 0.3f}, {"mic_distance", -0.25f}, {"reverb_mix", 0.16f}, {"tone", -1}});
constexpr auto kGOpenLidStudio = std::to_array<V>({{"mic_distance", -0.6f}, {"reverb_type", 2}, {"reverb_mix", 0.12f}, {"master_comp", 0.25f}});
constexpr auto kGKitchenUpright = std::to_array<V>({{"piano_size", 1.3f}, {"case_level", 0.34f}, {"case_ring", 0.6f}, {"case_wood", -0.2f}, {"board_fullness", 0.35f}, {"hammer_hardness", 0.45f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.18f}, {"stereo_width", 0.55f}, {"volume", 7.5f}});
constexpr auto kGChurchHallUpright = std::to_array<V>({{"piano_size", 1.3f}, {"unison_detune", 3.5f}, {"case_level", 0.3f}, {"board_fullness", 0.35f}, {"reverb_mix", 0.4f}, {"reverb_size", 0.8f}, {"reverb_decay", 3}, {"stereo_width", 0.5f}, {"volume", 7.5f}});
constexpr auto kGBrightStudioUpright = std::to_array<V>({{"piano_size", 1.32f}, {"hammer_hardness", 0.72f}, {"case_level", 0.34f}, {"case_ring", 0.8f}, {"board_fullness", 0.4f}, {"mic_distance", -0.5f}, {"reverb_mix", 0.1f}, {"stereo_width", 0.7f}, {"volume", 2.5f}});
constexpr auto kGTackPiano = std::to_array<V>({{"piano_size", 1.3f}, {"hammer_hardness", 0.95f}, {"hammer_hardening", 0.9f}, {"unison_detune", 7}, {"case_level", 0.3f}, {"board_fullness", 0.3f}, {"string_hf_damping", 0.7f}, {"reverb_mix", 0.12f}, {"volume", 2}});
constexpr auto kGMusicRoomUpright = std::to_array<V>({{"piano_size", 1.32f}, {"hammer_hardness", 0.4f}, {"case_level", 0.34f}, {"case_ring", 0.8f}, {"board_fullness", 0.4f}, {"reverb_mix", 0.16f}, {"reverb_size", 0.3f}, {"stereo_width", 0.6f}, {"volume", 3}});
constexpr auto kGAtticUpright = std::to_array<V>({{"piano_size", 1.28f}, {"unison_detune", 5}, {"stretch", 0.5f}, {"hammer_hardness", 0.35f}, {"tone", -3}, {"master_tape", 0.4f}, {"case_level", 0.3f}, {"case_ring", 0.5f}, {"case_wood", -0.5f}, {"reverb_mix", 0.14f}, {"stereo_width", 0.45f}, {"volume", 10}});
constexpr auto kGLoFiUpright = std::to_array<V>({{"piano_size", 1.3f}, {"hammer_hardness", 0.38f}, {"tone", -5}, {"master_tape", 0.7f}, {"master_comp", 0.4f}, {"stereo_width", 0.3f}, {"case_level", 0.3f}, {"reverb_mix", 0.08f}, {"volume", 7}});
constexpr auto kGMountainCabinUpright = std::to_array<V>({{"piano_size", 1.35f}, {"case_level", 0.4f}, {"case_ring", 1.2f}, {"case_wood", -0.6f}, {"reverb_type", 2}, {"reverb_mix", 0.24f}, {"stereo_width", 0.6f}, {"volume", 3}});
constexpr auto kGPubSingalong = std::to_array<V>({{"piano_size", 1.34f}, {"hammer_hardness", 0.78f}, {"unison_detune", 8}, {"case_level", 0.32f}, {"reverb_mix", 0.12f}, {"reverb_size", 0.22f}, {"tone", 1.5f}, {"volume", 2}});
constexpr auto kGOldSpinet = std::to_array<V>({{"piano_size", 1.1f}, {"hammer_hardness", 0.4f}, {"case_level", 0.28f}, {"case_ring", 0.5f}, {"board_fullness", 0.25f}, {"stereo_width", 0.45f}, {"reverb_mix", 0.14f}, {"volume", 7}});
constexpr auto kGPaperFelt = std::to_array<V>({{"hammer_hardness", 0.1f}, {"hammer_mass", 1.5f}, {"string_hf_damping", 1.8f}, {"tone", -2}, {"mic_distance", -0.6f}, {"reverb_mix", 0.14f}, {"volume", 0}});
constexpr auto kGWoolBlanket = std::to_array<V>({{"hammer_hardness", 0.05f}, {"hammer_mass", 1.6f}, {"string_hf_damping", 2.5f}, {"tone", -5}, {"reverb_mix", 0.18f}, {"board_fullness", 0.65f}, {"case_wood", -0.4f}, {"volume", -1.5f}});
constexpr auto kGFeltinTape = std::to_array<V>({{"hammer_hardness", 0.08f}, {"hammer_mass", 1.5f}, {"master_tape", 0.8f}, {"master_comp", 0.3f}, {"tone", -2.5f}, {"reverb_type", 1}, {"reverb_mix", 0.28f}, {"board_fullness", 0.65f}, {"volume", -1.5f}});
constexpr auto kGFeltPlate = std::to_array<V>({{"hammer_hardness", 0.07f}, {"hammer_mass", 1.5f}, {"reverb_type", 1}, {"reverb_mix", 0.5f}, {"reverb_decay", 4}, {"reverb_predelay", 30}, {"board_fullness", 0.65f}, {"case_wood", -0.4f}, {"volume", -3}});
constexpr auto kGSnowPiano = std::to_array<V>({{"hammer_hardness", 0.12f}, {"mic_distance", 1}, {"reverb_mix", 0.6f}, {"reverb_size", 1}, {"reverb_decay", 7}, {"volume", 0}});
constexpr auto kGMetalPrepared = std::to_array<V>({{"inharmonicity", 3.5f}, {"unison_detune", 9}, {"hammer_hardness", 0.7f}, {"strike_point", 0.7f}, {"reverb_mix", 0.3f}, {"volume", 2}});
constexpr auto kGDampenedStrings = std::to_array<V>({{"sustain", 0.2f}, {"string_hf_damping", 3}, {"hammer_hardness", 0.6f}, {"reverb_mix", 0.16f}, {"volume", 1.5f}});
constexpr auto kGLongSustainPiano = std::to_array<V>({{"sustain", 3}, {"sympathetic", 1}, {"reverb_mix", 0.4f}, {"reverb_size", 0.9f}, {"volume", 2}});
constexpr auto kGGhostGrand = std::to_array<V>({{"mic_distance", 1}, {"hammer_hardness", 0.3f}, {"tone", -3}, {"reverb_mix", 0.7f}, {"reverb_size", 1}, {"reverb_decay", 8}, {"reverb_predelay", 60}, {"volume", -3}});
constexpr auto kGGlassHarpPiano = std::to_array<V>({{"inharmonicity", 2.5f}, {"hammer_hardness", 0.25f}, {"sustain", 2}, {"strike_point", 1.4f}, {"reverb_mix", 0.45f}, {"volume", 3}});
constexpr auto kGMozartFortepiano = std::to_array<V>({{"piano_size", 2.1f}, {"hammer_mass", 0.6f}, {"hammer_hardness", 0.7f}, {"bridge_coupling", 1.5f}, {"sustain", 0.6f}, {"unison_detune", 1}, {"soundboard_resonance", 0.35f}, {"stretch", 0.4f}, {"tuning_a4", 430}, {"case_ring", 0.6f}, {"case_wood", 0.3f}, {"board_fullness", 0.3f}, {"reverb_mix", 0.18f}, {"volume", 5}});
constexpr auto kGSquarePiano = std::to_array<V>({{"piano_size", 1.2f}, {"hammer_mass", 0.55f}, {"hammer_hardness", 0.6f}, {"sustain", 0.45f}, {"unison_detune", 1.5f}, {"tuning_a4", 430}, {"case_level", 0.25f}, {"case_ring", 0.5f}, {"board_fullness", 0.2f}, {"reverb_mix", 0.2f}, {"stereo_width", 0.5f}, {"volume", 7}});
constexpr auto kGHarpsichordinChurch = std::to_array<V>({{"single_strings_top", 20}, {"double_strings_top", 108}, {"excitation", 1}, {"piano_size", 2.3f}, {"unison_detune", 1.2f}, {"inharmonicity", 0.4f}, {"sustain", 0.8f}, {"string_hf_damping", 0.6f}, {"soundboard_resonance", 0.65f}, {"soundboard_brightness", 0.4f}, {"tuning_a4", 415}, {"stretch", 0}, {"damper_strength", 1.4f}, {"sympathetic", 0.3f}, {"case_level", 0.2f}, {"case_ring", 0.5f}, {"case_wood", 0.7f}, {"board_fullness", 0.2f}, {"reverb_mix", 0.42f}, {"reverb_size", 0.85f}, {"reverb_decay", 3.5f}});
constexpr auto kGVirginal = std::to_array<V>({{"single_strings_top", 108}, {"excitation", 1}, {"piano_size", 1.2f}, {"inharmonicity", 0.5f}, {"sustain", 0.6f}, {"string_hf_damping", 0.8f}, {"soundboard_brightness", 0.2f}, {"tuning_a4", 415}, {"stretch", 0}, {"case_level", 0.2f}, {"case_ring", 0.4f}, {"case_wood", 0.5f}, {"board_fullness", 0.2f}, {"stereo_width", 0.4f}, {"reverb_mix", 0.14f}, {"volume", -1}});
constexpr auto kGClavichord = std::to_array<V>({{"single_strings_top", 108}, {"hammer_mass", 0.5f}, {"hammer_hardness", 0.9f}, {"piano_size", 1.1f}, {"sustain", 0.35f}, {"strike_point", 0.6f}, {"string_hf_damping", 1.4f}, {"tuning_a4", 415}, {"stretch", 0}, {"case_level", 0.2f}, {"case_ring", 0.4f}, {"reverb_mix", 0.1f}, {"stereo_width", 0.35f}, {"volume", 12}});
constexpr auto kGWarmTineBallad = std::to_array<V>({{"ep_bell", 0.3f}, {"ep_hardness", 0.4f}, {"ep_treble", -2}, {"fx_chorus", 0.3f}, {"fx_chorus_rate", 0.4f}, {"reverb_mix", 0.24f}});
constexpr auto kGBrightPopTine = std::to_array<V>({{"ep_bell", 0.85f}, {"ep_hardness", 0.75f}, {"ep_treble", 3}, {"ep_bass", -1.5f}, {"fx_chorus", 0.25f}, {"reverb_mix", 0.2f}});
constexpr auto kGDrivenStageTine = std::to_array<V>({{"ep_drive", 0.55f}, {"ep_pickup_proximity", 0.8f}, {"ep_pickup_symmetry", 0.75f}, {"ep_hardness", 0.7f}, {"reverb_mix", 0.1f}});
constexpr auto kGSlowPanTine = std::to_array<V>({{"ep_tremolo_depth", 0.7f}, {"ep_tremolo_rate", 3.2f}, {"ep_tremolo_stereo", 1}, {"reverb_mix", 0.18f}});
constexpr auto kGPlateTine = std::to_array<V>({{"reverb_type", 1}, {"reverb_mix", 0.34f}, {"reverb_decay", 2.6f}, {"reverb_predelay", 20}, {"fx_chorus", 0.2f}});
constexpr auto kGSpringTine = std::to_array<V>({{"reverb_type", 3}, {"reverb_mix", 0.3f}, {"ep_drive", 0.2f}, {"ep_tremolo_depth", 0.3f}, {"ep_tremolo_rate", 5}});
constexpr auto kGTapeEchoTine = std::to_array<V>({{"fx_delay", 0.32f}, {"fx_delay_sync", 2}, {"fx_delay_feedback", 0.42f}, {"master_tape", 0.3f}, {"reverb_mix", 0.18f}});
constexpr auto kGVelvetTine = std::to_array<V>({{"ep_hardness", 0.25f}, {"ep_bell", 0.15f}, {"ep_treble", -5}, {"ep_bass", 1.5f}, {"reverb_mix", 0.2f}});
constexpr auto kGBellTineBallad = std::to_array<V>({{"ep_bell", 1}, {"ep_hardness", 0.85f}, {"ep_treble", 4}, {"ep_bass", -3}, {"fx_chorus", 0.5f}, {"fx_chorus_rate", 0.6f}, {"reverb_mix", 0.34f}});
constexpr auto kGFunkTine = std::to_array<V>({{"ep_pickup_proximity", 0.95f}, {"ep_pickup_symmetry", 0.85f}, {"ep_drive", 0.35f}, {"ep_hardness", 0.8f}, {"reverb_mix", 0.05f}});
constexpr auto kGPhasedTineBallad = std::to_array<V>({{"fx_phaser", 0.5f}, {"fx_phaser_rate", 0.25f}, {"ep_bell", 0.5f}, {"reverb_mix", 0.22f}});
constexpr auto kGThickChorusTine = std::to_array<V>({{"fx_chorus", 0.85f}, {"fx_chorus_rate", 0.8f}, {"ep_bell", 0.6f}, {"reverb_mix", 0.22f}});
constexpr auto kGCompressedTine = std::to_array<V>({{"master_comp", 0.6f}, {"ep_hardness", 0.45f}, {"reverb_mix", 0.14f}});
constexpr auto kGReedWarm = std::to_array<V>({{"ep_type", 1}, {"ep_hardness", 0.35f}, {"ep_treble", -3}, {"reverb_mix", 0.16f}, {"volume", 4}});
constexpr auto kGReedBark = std::to_array<V>({{"ep_type", 1}, {"ep_hardness", 0.85f}, {"ep_drive", 0.5f}, {"ep_pickup_proximity", 0.95f}, {"reverb_mix", 0.08f}});
constexpr auto kGReedEcho = std::to_array<V>({{"ep_type", 1}, {"fx_delay", 0.3f}, {"fx_delay_time", 130}, {"fx_delay_feedback", 0.2f}, {"reverb_mix", 0.14f}, {"volume", 3}});
constexpr auto kGReedSpring = std::to_array<V>({{"ep_type", 1}, {"reverb_type", 3}, {"reverb_mix", 0.28f}, {"ep_tremolo_depth", 0.35f}, {"ep_tremolo_rate", 5.2f}, {"volume", 3}});
constexpr auto kGReedChorus = std::to_array<V>({{"ep_type", 1}, {"fx_chorus", 0.55f}, {"reverb_mix", 0.22f}, {"volume", 3}});
constexpr auto kGReedLoFi = std::to_array<V>({{"ep_type", 1}, {"ep_treble", -7}, {"ep_drive", 0.3f}, {"fx_chorus", 0.35f}, {"fx_chorus_rate", 2}, {"master_tape", 0.6f}, {"reverb_mix", 0.12f}, {"volume", 2.5f}});
constexpr auto kGReedPhaseFunk = std::to_array<V>({{"ep_type", 1}, {"fx_phaser", 0.65f}, {"fx_phaser_rate", 1.6f}, {"ep_drive", 0.3f}, {"ep_hardness", 0.7f}, {"reverb_mix", 0.08f}, {"volume", 2}});
constexpr auto kGToyTine = std::to_array<V>({{"ep_decay", 0.4f}, {"ep_bell", 1}, {"ep_hardness", 0.9f}, {"ep_bass", -6}, {"ep_treble", 3}, {"reverb_mix", 0.2f}, {"volume", 4}});
constexpr auto kGStageTineRotary = std::to_array<V>({{"fx_rotary", 0.9f}, {"rotary_speed", 0}, {"ep_drive", 0.25f}, {"reverb_mix", 0.14f}, {"volume", -1}});
constexpr auto kGFastRotaryReed = std::to_array<V>({{"ep_type", 1}, {"fx_rotary", 1}, {"rotary_speed", 1}, {"ep_drive", 0.4f}, {"reverb_mix", 0.1f}});
constexpr auto kGNightClubTine = std::to_array<V>({{"ep_bell", 0.35f}, {"ep_hardness", 0.45f}, {"ep_treble", -1.5f}, {"fx_chorus", 0.18f}, {"ep_tremolo_depth", 0.15f}, {"ep_tremolo_rate", 4}, {"reverb_type", 2}, {"reverb_mix", 0.2f}});
constexpr auto kGLongDecayTine = std::to_array<V>({{"ep_decay", 1.6f}, {"ep_bell", 0.5f}, {"fx_chorus", 0.3f}, {"fx_delay", 0.2f}, {"fx_delay_sync", 1}, {"reverb_mix", 0.4f}, {"reverb_size", 0.8f}});
constexpr auto kGJimmysCombo = organ("868400000", std::to_array<V>({{"perc_on", 1}, {"perc_harmonic", 1}, {"perc_decay", 0}, {"vibrato_mode", 4}, {"key_click", 0.7f}, {"organ_drive", 0.3f}, {"organ_tone", 0.45f}, {"volume", -1}}));
constexpr auto kGBigEightFoot = organ("878000000", std::to_array<V>({{"vibrato_mode", 6}, {"organ_drive", 0.15f}, {"volume", -1}}));
constexpr auto kGAllStopsOut = organ("888888888", std::to_array<V>({{"organ_drive", 0.45f}, {"rotary_speed", 1}, {"key_click", 0.5f}, {"volume", -1.5f}}));
constexpr auto kGShuffleDrawbars = organ("888400000", std::to_array<V>({{"vibrato_mode", 6}, {"organ_drive", 0.35f}, {"key_click", 0.6f}, {"volume", -2}}));
constexpr auto kGCleanSecondPerc = organ("808000000", std::to_array<V>({{"perc_on", 1}, {"perc_harmonic", 0}, {"perc_decay", 1}, {"key_click", 0.3f}, {"vibrato_mode", 5}, {"volume", 3}}));
constexpr auto kGGospelShout = organ("888848888", std::to_array<V>({{"organ_drive", 0.6f}, {"rotary_speed", 1}, {"vibrato_mode", 6}, {"volume", 1}}));
constexpr auto kGSundayMorning = organ("008500000", std::to_array<V>({{"vibrato_mode", 5}, {"rotary_speed", 0}, {"organ_tone", 0.45f}, {"reverb_mix", 0.26f}, {"volume", 6.5f}}));
constexpr auto kGRockScreamer = organ("888000088", std::to_array<V>({{"organ_drive", 0.85f}, {"rotary_speed", 1}, {"key_click", 0.8f}, {"volume", 5.5f}}));
constexpr auto kGPurpleOrgan = organ("888000000", std::to_array<V>({{"organ_drive", 0.8f}, {"organ_tone", 0.45f}, {"rotary_mix", 0.6f}, {"volume", 7.5f}}));
constexpr auto kGWhiterShade = organ("688600000", std::to_array<V>({{"vibrato_mode", 3}, {"rotary_speed", 0}, {"reverb_mix", 0.3f}, {"volume", 0}}));
constexpr auto kGSkaBubble = organ("808000000", std::to_array<V>({{"perc_on", 1}, {"perc_harmonic", 1}, {"perc_decay", 0}, {"rotary_mix", 0}, {"key_click", 0.5f}, {"volume", 3}}));
constexpr auto kGSkatingRink = organ("808808008", std::to_array<V>({{"vibrato_mode", 2}, {"key_click", 0.3f}, {"rotary_mix", 0}, {"reverb_mix", 0.3f}, {"volume", 0}}));
constexpr auto kGCinemaLobby = organ("608606000", std::to_array<V>({{"vibrato_mode", 6}, {"rotary_speed", 1}, {"reverb_mix", 0.34f}, {"volume", 4}}));
constexpr auto kGPedalPoint = organ("850000000", std::to_array<V>({{"key_click", 0.15f}, {"organ_tone", 0.4f}, {"rotary_mix", 0.2f}, {"reverb_mix", 0.18f}, {"volume", 4}}));
constexpr auto kGSoftPadDrawbars = organ("804000000", std::to_array<V>({{"key_click", 0}, {"vibrato_mode", 4}, {"organ_tone", 0.4f}, {"reverb_mix", 0.34f}, {"reverb_size", 0.7f}, {"volume", 4}}));
constexpr auto kGHollowFifth = organ("080800000", std::to_array<V>({{"key_click", 0.2f}, {"rotary_speed", 0}, {"reverb_mix", 0.3f}, {"volume", 4}}));
constexpr auto kGUpperWhistle = organ("000000888", std::to_array<V>({{"key_click", 0.5f}, {"vibrato_mode", 3}, {"reverb_mix", 0.2f}, {"volume", 3}}));
constexpr auto kGSoulStack = organ("888500000", std::to_array<V>({{"organ_drive", 0.25f}, {"rotary_speed", 1}, {"vibrato_mode", 6}, {"volume", -2}}));
constexpr auto kGDirtyBluesPerc = organ("888000000", std::to_array<V>({{"perc_on", 1}, {"perc_harmonic", 0}, {"perc_decay", 0}, {"organ_drive", 0.5f}, {"rotary_speed", 0}, {"volume", -2}}));
constexpr auto kGLeakyWheels = organ("888500000", std::to_array<V>({{"leakage", 0.6f}, {"key_click", 0.9f}, {"organ_tone", 0.5f}, {"vibrato_mode", 5}, {"volume", -2}}));
constexpr auto kGTapeOrgan = organ("878600000", std::to_array<V>({{"master_tape", 0.7f}, {"master_comp", 0.3f}, {"vibrato_mode", 6}, {"rotary_speed", 1}, {"volume", -1}}));
constexpr auto kGSpringOrgan = organ("808800000", std::to_array<V>({{"reverb_type", 3}, {"reverb_mix", 0.34f}, {"vibrato_mode", 2}, {"rotary_mix", 0}, {"volume", -4}}));
constexpr auto kGQuietBalladBars = organ("006800000", std::to_array<V>({{"vibrato_mode", 5}, {"key_click", 0.1f}, {"organ_tone", 0.45f}, {"reverb_mix", 0.26f}, {"volume", 8}}));
constexpr auto kGReggaeChop = organ("888000000", std::to_array<V>({{"perc_on", 1}, {"perc_harmonic", 1}, {"perc_decay", 0}, {"perc_volume", 1}, {"rotary_mix", 0}, {"volume", 0}}));
constexpr auto kGMicBackRotary = organ("888600000", std::to_array<V>({{"rotary_speed", 1}, {"rotary_mic_distance", 1}, {"reverb_mix", 0.3f}, {"vibrato_mode", 6}, {"volume", -2}}));
constexpr auto kGSurfCombo = organ("808080800", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 2}, {"organ_tone", 0.8f}, {"reverb_type", 3}, {"reverb_mix", 0.3f}}));
constexpr auto kGSixtiesBeatCombo = organ("808800000", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 3}, {"organ_tone", 0.75f}, {"reverb_mix", 0.14f}, {"volume", 2}}));
constexpr auto kGDarkCombo = organ("880000000", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 1}, {"organ_tone", 0.35f}, {"reverb_mix", 0.18f}, {"volume", 3}}));
constexpr auto kGPsychCombo = organ("808080800", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"fx_phaser", 0.6f}, {"fx_phaser_rate", 0.5f}, {"fx_delay", 0.3f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.2f}}));
constexpr auto kGGarageFuzzCombo = organ("888080000", std::to_array<V>({{"organ_type", 1}, {"key_click", 0}, {"leakage", 0}, {"rotary_mix", 0}, {"organ_drive", 0.7f}, {"organ_tone", 0.7f}, {"reverb_mix", 0.08f}, {"volume", 0.5f}}));
constexpr auto kGBaroqueFlutes = organ("008400000", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.5f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.4f}, {"reverb_mix", 0.45f}, {"reverb_decay", 3.5f}, {"reverb_size", 0.75f}, {"volume", 8.5f}}));
constexpr auto kGPlenum = organ("806868648", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.5f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.75f}, {"reverb_mix", 0.55f}, {"reverb_decay", 5.5f}, {"reverb_size", 1}, {"volume", -0.5f}}));
constexpr auto kGCathedralReeds = organ("888886800", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.4f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.9f}, {"reverb_mix", 0.6f}, {"reverb_decay", 6.5f}, {"reverb_size", 1}, {"volume", -5}}));
constexpr auto kGQuietGedackt = organ("008000000", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.6f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.3f}, {"reverb_mix", 0.3f}, {"reverb_decay", 2.5f}, {"volume", 10.5f}}));
constexpr auto kGVillageChurch = organ("608600000", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.5f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.55f}, {"reverb_mix", 0.38f}, {"reverb_decay", 2.8f}, {"reverb_size", 0.6f}, {"volume", 5.5f}}));
constexpr auto kGTremblingVoices = organ("006600000", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.3f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 4}, {"organ_tone", 0.45f}, {"reverb_mix", 0.5f}, {"reverb_decay", 4}, {"reverb_size", 0.9f}, {"volume", 12}}));
constexpr auto kGPedalSixteen = organ("880000000", std::to_array<V>({{"organ_type", 2}, {"key_click", 0.3f}, {"leakage", 0}, {"rotary_mix", 0}, {"vibrato_mode", 0}, {"organ_tone", 0.45f}, {"reverb_mix", 0.5f}, {"reverb_decay", 5}, {"reverb_size", 1}, {"volume", 4}}));
constexpr auto kGMorningHaze = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.4f}, {"synth_lfo_pulse", 0.3f}, {"synth_lfo_rate", 0.4f}, {"synth_cutoff", 1000}, {"synth_attack", 0.8f}, {"synth_sustain", 1}, {"synth_release", 1.4f}, {"synth_vintage", 0.3f}, {"synth_pan_spread", 0.5f}, {"reverb_mix", 0.42f}, {"fx_chorus", 0.2f}, {"volume", -4.5f}});
constexpr auto kGWarmBlanket = std::to_array<V>({{"synth_filter_type", 1}, {"synth_unison", 4}, {"synth_spread", 14}, {"synth_cutoff", 520}, {"synth_filter_env", 0.1f}, {"synth_attack", 0.6f}, {"synth_sustain", 1}, {"synth_release", 1.2f}, {"synth_vintage", 0.3f}, {"reverb_mix", 0.34f}});
constexpr auto kGOpenSky = std::to_array<V>({{"synth_unison", 4}, {"synth_spread", 20}, {"synth_noise", 0.1f}, {"synth_cutoff", 3400}, {"synth_key_track", 0.8f}, {"synth_filter_env", 0.05f}, {"synth_attack", 0.9f}, {"synth_sustain", 1}, {"synth_release", 2}, {"synth_pan_spread", 0.6f}, {"reverb_mix", 0.5f}, {"reverb_size", 0.9f}});
constexpr auto kGDeepCurrent = std::to_array<V>({{"synth_filter_type", 1}, {"synth_unison", 3}, {"synth_spread", 16}, {"synth_cutoff", 400}, {"synth_resonance", 0.3f}, {"synth_lfo_rate", 0.1f}, {"synth_lfo_filter", 0.4f}, {"synth_attack", 1.2f}, {"synth_sustain", 1}, {"synth_release", 2}, {"reverb_mix", 0.45f}});
constexpr auto kGEightiesStrings = std::to_array<V>({{"synth_wave2", 0}, {"synth_unison", 4}, {"synth_spread", 16}, {"synth_cutoff", 3000}, {"synth_key_track", 0.8f}, {"synth_filter_env", 0.06f}, {"synth_attack", 0.3f}, {"synth_sustain", 1}, {"synth_release", 0.9f}, {"synth_vibrato", 0.06f}, {"synth_lfo_rate", 5.2f}, {"fx_chorus", 0.6f}, {"fx_chorus_rate", 0.9f}, {"reverb_mix", 0.34f}, {"volume", -3.5f}});
constexpr auto kGCelloSection = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 0}, {"synth_osc2_mix", 0.5f}, {"synth_pulse_width", 0.42f}, {"synth_lfo_pulse", 0.25f}, {"synth_lfo_rate", 4.5f}, {"synth_vibrato", 0.1f}, {"synth_lfo_delay", 0.8f}, {"synth_cutoff", 1200}, {"synth_key_track", 0.6f}, {"synth_attack", 0.4f}, {"synth_sustain", 1}, {"synth_release", 0.7f}, {"reverb_mix", 0.38f}, {"volume", -6}});
constexpr auto kGHighViolins = std::to_array<V>({{"synth_unison", 3}, {"synth_spread", 10}, {"synth_cutoff", 4200}, {"synth_key_track", 0.9f}, {"synth_attack", 0.5f}, {"synth_sustain", 1}, {"synth_release", 0.8f}, {"synth_vibrato", 0.14f}, {"synth_lfo_rate", 5.6f}, {"synth_lfo_delay", 0.9f}, {"reverb_mix", 0.42f}});
constexpr auto kGHallChoir = std::to_array<V>({{"synth_wave1", 2}, {"synth_wave2", 0}, {"synth_osc2_mix", 0.3f}, {"synth_unison", 5}, {"synth_spread", 14}, {"synth_filter_type", 2}, {"synth_cutoff", 800}, {"synth_resonance", 0.35f}, {"synth_attack", 0.6f}, {"synth_sustain", 1}, {"synth_release", 1.4f}, {"synth_vibrato", 0.05f}, {"synth_lfo_rate", 4.8f}, {"reverb_mix", 0.55f}, {"reverb_size", 0.9f}, {"volume", 10.5f}});
constexpr auto kGAahVoices = std::to_array<V>({{"synth_filter_type", 2}, {"synth_cutoff", 1200}, {"synth_resonance", 0.5f}, {"synth_unison", 4}, {"synth_spread", 12}, {"synth_attack", 0.5f}, {"synth_sustain", 1}, {"synth_release", 1.2f}, {"synth_lfo_rate", 0.2f}, {"synth_lfo_filter", 0.2f}, {"synth_lfo_shape", 1}, {"reverb_mix", 0.48f}, {"volume", 8}});
constexpr auto kGDustyTapePad = std::to_array<V>({{"synth_filter_type", 1}, {"synth_cutoff", 900}, {"synth_vintage", 1}, {"synth_vibrato", 0.05f}, {"synth_lfo_rate", 0.5f}, {"synth_attack", 0.4f}, {"synth_sustain", 1}, {"synth_release", 1}, {"master_tape", 0.8f}, {"tone", -2}, {"reverb_mix", 0.26f}, {"volume", -4}});
constexpr auto kGGlassPad = std::to_array<V>({{"synth_wave1", 3}, {"synth_wave2", 3}, {"synth_osc2_semitones", 12}, {"synth_osc2_mix", 0.6f}, {"synth_detune", 5}, {"synth_cutoff", 7000}, {"synth_filter_env", 0}, {"synth_attack", 0.9f}, {"synth_sustain", 1}, {"synth_release", 2.5f}, {"fx_chorus", 0.3f}, {"reverb_mix", 0.55f}});
constexpr auto kGSyncPad = std::to_array<V>({{"synth_sync", 1}, {"synth_poly_env", 0.25f}, {"synth_filter_attack", 3}, {"synth_filter_decay", 4}, {"synth_filter_sustain", 0.4f}, {"synth_filter_env", 0.1f}, {"synth_osc2_mix", 0.2f}, {"synth_detune", 0}, {"synth_cutoff", 2400}, {"synth_attack", 0.5f}, {"synth_sustain", 1}, {"synth_release", 1.4f}, {"reverb_mix", 0.42f}});
constexpr auto kGFilterTide = std::to_array<V>({{"synth_filter_type", 1}, {"synth_cutoff", 300}, {"synth_resonance", 0.4f}, {"synth_filter_env", 0.5f}, {"synth_filter_attack", 2}, {"synth_filter_decay", 3}, {"synth_filter_sustain", 0.2f}, {"synth_attack", 0.4f}, {"synth_sustain", 1}, {"synth_release", 1.5f}, {"reverb_mix", 0.42f}});
constexpr auto kGDarkMatter = std::to_array<V>({{"synth_filter_type", 1}, {"synth_unison", 3}, {"synth_spread", 8}, {"synth_osc2_semitones", -12}, {"synth_cutoff", 220}, {"synth_resonance", 0.5f}, {"synth_lfo_rate", 0.07f}, {"synth_lfo_filter", 0.35f}, {"synth_attack", 1.8f}, {"synth_sustain", 1}, {"synth_release", 3}, {"reverb_mix", 0.55f}});
constexpr auto kGSilverLining = std::to_array<V>({{"synth_filter_type", 2}, {"synth_cutoff", 2400}, {"synth_resonance", 0.3f}, {"synth_unison", 5}, {"synth_spread", 24}, {"synth_attack", 0.5f}, {"synth_sustain", 1}, {"synth_release", 1.4f}, {"fx_chorus", 0.35f}, {"reverb_mix", 0.42f}, {"volume", 10.5f}});
constexpr auto kGSectionBrass = std::to_array<V>({{"synth_cutoff", 480}, {"synth_resonance", 0.1f}, {"synth_filter_env", 0.5f}, {"synth_filter_attack", 0.1f}, {"synth_filter_decay", 0.8f}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.05f}, {"synth_sustain", 0.95f}, {"synth_release", 0.3f}, {"synth_detune", 8}, {"synth_vintage", 0.3f}, {"reverb_mix", 0.26f}});
constexpr auto kGBrightHorns = std::to_array<V>({{"synth_wave2", 1}, {"synth_cutoff", 900}, {"synth_filter_env", 0.5f}, {"synth_filter_attack", 0.02f}, {"synth_filter_decay", 0.35f}, {"synth_filter_sustain", 0.35f}, {"synth_attack", 0.01f}, {"synth_sustain", 0.8f}, {"synth_release", 0.2f}, {"synth_drive", 0.2f}, {"reverb_mix", 0.2f}, {"volume", -3}});
constexpr auto kGSoftFrenchHorns = std::to_array<V>({{"synth_wave1", 2}, {"synth_wave2", 0}, {"synth_osc2_mix", 0.4f}, {"synth_filter_type", 1}, {"synth_cutoff", 560}, {"synth_filter_env", 0.35f}, {"synth_filter_attack", 0.15f}, {"synth_filter_decay", 0.9f}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.1f}, {"synth_sustain", 0.95f}, {"synth_release", 0.4f}, {"reverb_mix", 0.4f}});
constexpr auto kGSaxPadBrass = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.22f}, {"synth_cutoff", 800}, {"synth_resonance", 0.2f}, {"synth_filter_env", 0.35f}, {"synth_filter_attack", 0.06f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.03f}, {"synth_sustain", 0.9f}, {"synth_release", 0.2f}, {"reverb_mix", 0.22f}});
constexpr auto kGPolyFanfare = std::to_array<V>({{"synth_unison", 3}, {"synth_spread", 16}, {"synth_cutoff", 600}, {"synth_filter_env", 0.55f}, {"synth_filter_attack", 0.05f}, {"synth_filter_decay", 0.6f}, {"synth_filter_sustain", 0.45f}, {"synth_attack", 0.02f}, {"synth_sustain", 0.9f}, {"synth_release", 0.3f}, {"synth_drive", 0.25f}, {"synth_pan_spread", 0.5f}, {"fx_chorus", 0.25f}, {"reverb_mix", 0.3f}});
constexpr auto kGSoftDigitalKeys = std::to_array<V>({{"synth_wave1", 3}, {"synth_wave2", 3}, {"synth_osc2_semitones", 24}, {"synth_poly_osc", 0.08f}, {"synth_poly_env", 0.04f}, {"synth_osc2_mix", 0.12f}, {"synth_filter_decay", 0.6f}, {"synth_filter_sustain", 0}, {"synth_cutoff", 6000}, {"synth_filter_env", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 1.8f}, {"synth_sustain", 0}, {"synth_release", 0.6f}, {"fx_chorus", 0.35f}, {"reverb_mix", 0.28f}, {"volume", 7}});
constexpr auto kGTineMachine = std::to_array<V>({{"synth_wave1", 3}, {"synth_wave2", 3}, {"synth_osc2_semitones", 12}, {"synth_detune", 2}, {"synth_poly_osc", 0.14f}, {"synth_poly_env", 0.1f}, {"synth_osc2_mix", 0.05f}, {"synth_filter_decay", 0.4f}, {"synth_filter_sustain", 0}, {"synth_cutoff", 5000}, {"synth_filter_env", 0.2f}, {"synth_attack", 0.002f}, {"synth_decay", 1.6f}, {"synth_sustain", 0.1f}, {"synth_release", 0.5f}, {"fx_chorus", 0.4f}, {"reverb_mix", 0.26f}, {"volume", 7}});
constexpr auto kGMetalPlates = std::to_array<V>({{"synth_wave1", 3}, {"synth_wave2", 1}, {"synth_osc2_semitones", 19}, {"synth_detune", 13}, {"synth_poly_osc", 0.35f}, {"synth_osc2_mix", 0.1f}, {"synth_cutoff", 5000}, {"synth_attack", 0.002f}, {"synth_decay", 2}, {"synth_sustain", 0}, {"synth_release", 1}, {"reverb_mix", 0.4f}, {"volume", 5}});
constexpr auto kGWoodBlocks = std::to_array<V>({{"synth_wave1", 3}, {"synth_wave2", 3}, {"synth_osc2_semitones", 12}, {"synth_poly_osc", 0.2f}, {"synth_filter_type", 2}, {"synth_cutoff", 900}, {"synth_key_track", 0.8f}, {"synth_resonance", 0.45f}, {"synth_drive", 0.4f}, {"synth_attack", 0.001f}, {"synth_decay", 0.35f}, {"synth_sustain", 0.5f}, {"synth_release", 0.1f}, {"reverb_mix", 0.16f}, {"volume", 12}});
constexpr auto kGPluckHarpSynth = std::to_array<V>({{"synth_cutoff", 500}, {"synth_filter_env", 0.55f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.35f}, {"synth_filter_sustain", 0}, {"synth_attack", 0.001f}, {"synth_decay", 1.8f}, {"synth_sustain", 0.25f}, {"synth_release", 0.4f}, {"reverb_mix", 0.3f}, {"volume", 12}});
constexpr auto kGPluckedPulse = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 600}, {"synth_filter_env", 0.5f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.25f}, {"synth_filter_sustain", 0.05f}, {"synth_attack", 0.001f}, {"synth_decay", 1.2f}, {"synth_sustain", 0.3f}, {"synth_release", 0.25f}, {"reverb_mix", 0.24f}, {"volume", 9}});
constexpr auto kGStabHouse = std::to_array<V>({{"synth_filter_type", 1}, {"synth_unison", 2}, {"synth_spread", 10}, {"synth_cutoff", 700}, {"synth_resonance", 0.25f}, {"synth_filter_env", 0.4f}, {"synth_filter_attack", 0.002f}, {"synth_filter_decay", 0.2f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.6f}, {"synth_sustain", 0.35f}, {"synth_release", 0.15f}, {"synth_drive", 0.3f}, {"fx_delay", 0.25f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.2f}, {"volume", 9.5f}});
constexpr auto kGToyOrganSynth = std::to_array<V>({{"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_cutoff", 3000}, {"synth_attack", 0.002f}, {"synth_sustain", 0.8f}, {"synth_release", 0.05f}, {"synth_vintage", 0.5f}, {"master_tape", 0.4f}, {"reverb_mix", 0.1f}, {"volume", -5}});
constexpr auto kGAccordionReeds = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.2f}, {"synth_detune", 12}, {"synth_cutoff", 2600}, {"synth_attack", 0.02f}, {"synth_sustain", 0.95f}, {"synth_release", 0.08f}, {"reverb_mix", 0.16f}, {"volume", -4}});
constexpr auto kGBouncyMono = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_osc2_semitones", -12}, {"synth_cutoff", 260}, {"synth_resonance", 0.35f}, {"synth_filter_env", 0.45f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.2f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_sustain", 0.7f}, {"synth_release", 0.08f}, {"reverb_mix", 0.03f}, {"volume", 12}});
constexpr auto kGSoftSub = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 3}, {"synth_osc2_mix", 0}, {"synth_sub", 0.4f}, {"synth_cutoff", 500}, {"synth_filter_env", 0}, {"synth_attack", 0.01f}, {"synth_sustain", 1}, {"synth_release", 0.12f}, {"reverb_mix", 0.02f}});
constexpr auto kGSquareBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_sub", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 480}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.3f}, {"synth_attack", 0.003f}, {"synth_sustain", 0.9f}, {"synth_release", 0.1f}, {"reverb_mix", 0.03f}});
constexpr auto kGSawBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_osc2_semitones", -12}, {"synth_detune", 5}, {"synth_filter_type", 1}, {"synth_cutoff", 700}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.4f}, {"synth_drive", 0.2f}, {"synth_attack", 0.002f}, {"synth_sustain", 0.9f}, {"synth_release", 0.1f}, {"reverb_mix", 0.03f}});
constexpr auto kGAcidLine = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 0}, {"synth_osc2_mix", 0}, {"synth_filter_type", 1}, {"synth_cutoff", 280}, {"synth_resonance", 0.72f}, {"synth_filter_env", 0.5f}, {"synth_filter_decay", 0.22f}, {"synth_filter_sustain", 0.05f}, {"synth_attack", 0.002f}, {"synth_sustain", 0.6f}, {"synth_release", 0.08f}, {"synth_glide", 0.07f}, {"synth_drive", 0.35f}, {"reverb_mix", 0.04f}});
constexpr auto kGResoSquare = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_filter_type", 1}, {"synth_cutoff", 320}, {"synth_resonance", 0.6f}, {"synth_filter_env", 0.4f}, {"synth_filter_decay", 0.35f}, {"synth_filter_sustain", 0.1f}, {"synth_sustain", 0.7f}, {"synth_release", 0.08f}, {"reverb_mix", 0.04f}});
constexpr auto kGFingerBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 2}, {"synth_wave2", 0}, {"synth_osc2_mix", 0.3f}, {"synth_cutoff", 800}, {"synth_filter_env", 0.3f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.12f}, {"synth_filter_sustain", 0.2f}, {"synth_attack", 0.002f}, {"synth_decay", 0.7f}, {"synth_sustain", 0.35f}, {"synth_release", 0.08f}, {"reverb_mix", 0.03f}, {"volume", 12}});
constexpr auto kGSlapMachine = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 1}, {"synth_pulse_width", 0.3f}, {"synth_osc2_mix", 0.2f}, {"synth_filter_type", 2}, {"synth_cutoff", 700}, {"synth_resonance", 0.3f}, {"synth_filter_env", 0.5f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.1f}, {"synth_filter_sustain", 0.15f}, {"synth_attack", 0.001f}, {"synth_decay", 0.7f}, {"synth_sustain", 0.5f}, {"synth_release", 0.06f}, {"reverb_mix", 0.03f}, {"volume", 12}});
constexpr auto kGEightiesSequenceBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave2", 1}, {"synth_osc2_semitones", -12}, {"synth_filter_type", 1}, {"synth_cutoff", 340}, {"synth_resonance", 0.25f}, {"synth_filter_env", 0.35f}, {"synth_filter_decay", 0.14f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.3f}, {"synth_sustain", 0.5f}, {"synth_release", 0.07f}, {"reverb_mix", 0.03f}, {"volume", 12}});
constexpr auto kGPulseDroneBass = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_osc2_semitones", -12}, {"synth_lfo_pulse", 0.5f}, {"synth_lfo_rate", 0.6f}, {"synth_filter_type", 1}, {"synth_cutoff", 420}, {"synth_attack", 0.02f}, {"synth_sustain", 1}, {"synth_release", 0.2f}, {"reverb_mix", 0.05f}});
constexpr auto kGSyncGrowlBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_sync", 1}, {"synth_poly_env", 0.3f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.2f}, {"synth_filter_attack", 0.001f}, {"synth_osc2_mix", 0.2f}, {"synth_filter_type", 1}, {"synth_cutoff", 800}, {"synth_drive", 0.4f}, {"synth_attack", 0.002f}, {"synth_sustain", 0.9f}, {"synth_release", 0.1f}, {"reverb_mix", 0.04f}});
constexpr auto kGVelocityBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_osc2_semitones", -12}, {"synth_filter_type", 1}, {"synth_cutoff", 220}, {"synth_velocity", 1}, {"synth_filter_env", 0.35f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.3f}, {"synth_sustain", 0.9f}, {"synth_release", 0.1f}, {"reverb_mix", 0.03f}, {"volume", 7}});
constexpr auto kGUprightBassSynth = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 2}, {"synth_wave2", 3}, {"synth_osc2_mix", 0.3f}, {"synth_cutoff", 700}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.08f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.004f}, {"synth_decay", 0.9f}, {"synth_sustain", 0.2f}, {"synth_release", 0.15f}, {"synth_noise", 0.03f}, {"reverb_mix", 0.08f}, {"volume", 11.5f}});
constexpr auto kGTapeBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave2", 1}, {"synth_filter_type", 1}, {"synth_cutoff", 380}, {"master_tape", 0.8f}, {"synth_attack", 0.003f}, {"synth_sustain", 0.9f}, {"synth_release", 0.1f}, {"synth_vintage", 0.3f}, {"reverb_mix", 0.03f}});
constexpr auto kGWobbleBass = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_osc2_semitones", -12}, {"synth_cutoff", 340}, {"synth_resonance", 0.45f}, {"synth_lfo_sync", 4}, {"synth_lfo_shape", 1}, {"synth_lfo_filter", 0.55f}, {"synth_attack", 0.002f}, {"synth_sustain", 1}, {"synth_release", 0.1f}, {"synth_drive", 0.3f}, {"reverb_mix", 0.03f}});
constexpr auto kGRoundSolo = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 1}, {"synth_wave2", 2}, {"synth_pulse_width", 0.45f}, {"synth_cutoff", 1400}, {"synth_filter_type", 1}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.015f}, {"synth_sustain", 0.95f}, {"synth_release", 0.2f}, {"synth_glide", 0.05f}, {"synth_vibrato", 0.16f}, {"synth_lfo_rate", 5.4f}, {"synth_lfo_delay", 0.6f}, {"reverb_mix", 0.24f}});
constexpr auto kGBrassLead = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_unison", 2}, {"synth_spread", 8}, {"synth_cutoff", 900}, {"synth_filter_env", 0.45f}, {"synth_filter_attack", 0.05f}, {"synth_filter_decay", 0.5f}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.02f}, {"synth_sustain", 0.9f}, {"synth_release", 0.15f}, {"synth_drive", 0.2f}, {"reverb_mix", 0.2f}});
constexpr auto kGSawSolo = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_unison", 3}, {"synth_spread", 12}, {"synth_cutoff", 2400}, {"synth_filter_env", 0.2f}, {"synth_filter_decay", 0.4f}, {"synth_filter_sustain", 0.5f}, {"synth_attack", 0.008f}, {"synth_sustain", 0.9f}, {"synth_release", 0.15f}, {"fx_delay", 0.2f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.24f}, {"volume", 4.5f}});
constexpr auto kGThinLead = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_pulse_width", 0.12f}, {"synth_cutoff", 3200}, {"synth_attack", 0.005f}, {"synth_sustain", 0.9f}, {"synth_release", 0.12f}, {"synth_vibrato", 0.14f}, {"synth_lfo_rate", 5.6f}, {"synth_lfo_delay", 0.5f}, {"reverb_mix", 0.18f}});
constexpr auto kGFluteLead = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 3}, {"synth_wave2", 2}, {"synth_osc2_mix", 0.2f}, {"synth_osc2_semitones", 12}, {"synth_noise", 0.08f}, {"synth_cutoff", 3000}, {"synth_filter_env", 0}, {"synth_attack", 0.06f}, {"synth_sustain", 1}, {"synth_release", 0.2f}, {"synth_glide", 0.03f}, {"synth_vibrato", 0.12f}, {"synth_lfo_rate", 5}, {"synth_lfo_delay", 0.7f}, {"reverb_mix", 0.32f}});
constexpr auto kGViolinLead = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_unison", 2}, {"synth_spread", 6}, {"synth_cutoff", 3800}, {"synth_key_track", 0.9f}, {"synth_filter_env", 0.05f}, {"synth_attack", 0.08f}, {"synth_sustain", 1}, {"synth_release", 0.25f}, {"synth_glide", 0.04f}, {"synth_vibrato", 0.22f}, {"synth_lfo_rate", 5.8f}, {"synth_lfo_delay", 0.5f}, {"reverb_mix", 0.36f}, {"volume", 5}});
constexpr auto kGPortamentoSquare = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 1}, {"synth_osc2_mix", 0}, {"synth_cutoff", 4000}, {"synth_attack", 0.003f}, {"synth_sustain", 0.9f}, {"synth_release", 0.06f}, {"synth_glide", 0.12f}, {"synth_vibrato", 0.1f}, {"synth_lfo_rate", 6}, {"synth_lfo_delay", 0.4f}, {"reverb_mix", 0.16f}});
constexpr auto kGScreamingSync = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_sync", 1}, {"synth_poly_env", 0.65f}, {"synth_filter_attack", 0.001f}, {"synth_filter_decay", 0.8f}, {"synth_filter_sustain", 0.35f}, {"synth_filter_env", 0.2f}, {"synth_osc2_mix", 0.15f}, {"synth_detune", 0}, {"synth_cutoff", 3600}, {"synth_drive", 0.45f}, {"synth_attack", 0.002f}, {"synth_sustain", 0.95f}, {"synth_release", 0.2f}, {"fx_delay", 0.2f}, {"fx_delay_sync", 3}, {"reverb_mix", 0.22f}});
constexpr auto kGPolyModHowl = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_poly_osc", 0.18f}, {"synth_osc2_semitones", -5}, {"synth_osc2_mix", 0.1f}, {"synth_filter_type", 1}, {"synth_cutoff", 1800}, {"synth_filter_env", 0.2f}, {"synth_attack", 0.005f}, {"synth_sustain", 0.9f}, {"synth_release", 0.15f}, {"reverb_mix", 0.2f}, {"volume", 4.5f}});
constexpr auto kGGrittyLead = std::to_array<V>({{"synth_voice_mode", 1}, {"synth_unison", 2}, {"synth_spread", 9}, {"synth_filter_type", 1}, {"synth_cutoff", 1500}, {"synth_resonance", 0.3f}, {"synth_filter_env", 0.2f}, {"synth_drive", 0.7f}, {"synth_attack", 0.005f}, {"synth_sustain", 0.95f}, {"synth_release", 0.15f}, {"reverb_mix", 0.2f}});
constexpr auto kGBentNoteLead = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 1}, {"synth_wave2", 0}, {"synth_osc2_mix", 0.4f}, {"synth_pulse_width", 0.35f}, {"synth_cutoff", 1800}, {"synth_attack", 0.01f}, {"synth_sustain", 0.95f}, {"synth_release", 0.2f}, {"synth_glide", 0.16f}, {"synth_vibrato", 0.2f}, {"synth_lfo_rate", 5.2f}, {"synth_lfo_delay", 0.6f}, {"reverb_mix", 0.24f}});
constexpr auto kGSoftSineLead = std::to_array<V>({{"synth_voice_mode", 2}, {"synth_wave1", 3}, {"synth_osc2_mix", 0}, {"synth_cutoff", 6000}, {"synth_filter_env", 0}, {"synth_attack", 0.02f}, {"synth_sustain", 1}, {"synth_release", 0.2f}, {"synth_glide", 0.05f}, {"synth_vibrato", 0.12f}, {"synth_lfo_rate", 5.4f}, {"synth_lfo_delay", 0.6f}, {"fx_delay", 0.2f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.3f}});
constexpr auto kGSlowEighths = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 1}, {"arp_octaves", 1}, {"arp_gate", 0.6f}, {"synth_wave2", 1}, {"synth_filter_type", 1}, {"synth_cutoff", 800}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.3f}, {"synth_filter_sustain", 0.2f}, {"synth_attack", 0.005f}, {"synth_decay", 0.5f}, {"synth_sustain", 0.5f}, {"synth_release", 0.2f}, {"fx_delay", 0.2f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.26f}, {"volume", 7.5f}});
constexpr auto kGRisingSixteenths = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 3}, {"arp_mode", 0}, {"arp_octaves", 4}, {"arp_gate", 0.6f}, {"synth_filter_type", 1}, {"synth_cutoff", 900}, {"synth_resonance", 0.25f}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.12f}, {"synth_filter_sustain", 0.1f}, {"synth_attack", 0.002f}, {"synth_decay", 0.2f}, {"synth_sustain", 0.5f}, {"synth_release", 0.1f}, {"reverb_mix", 0.26f}, {"volume", 12}});
constexpr auto kGFallingTriplets = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 2}, {"arp_mode", 1}, {"arp_octaves", 2}, {"arp_gate", 0.5f}, {"synth_wave1", 2}, {"synth_wave2", 3}, {"synth_osc2_mix", 0.3f}, {"synth_cutoff", 2400}, {"synth_filter_env", 0.2f}, {"synth_attack", 0.002f}, {"synth_decay", 0.4f}, {"synth_sustain", 0.1f}, {"synth_release", 0.3f}, {"reverb_mix", 0.34f}, {"volume", 10.5f}});
constexpr auto kGPatternBass = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 3}, {"arp_mode", 2}, {"arp_octaves", 1}, {"arp_gate", 0.6f}, {"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_osc2_semitones", -12}, {"synth_cutoff", 340}, {"synth_resonance", 0.3f}, {"synth_filter_env", 0.35f}, {"synth_filter_decay", 0.12f}, {"synth_filter_sustain", 0.1f}, {"synth_sustain", 0.6f}, {"synth_release", 0.06f}, {"reverb_mix", 0.03f}, {"volume", 10}});
constexpr auto kGPingPongArp = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 3}, {"arp_mode", 2}, {"arp_octaves", 2}, {"arp_gate", 0.4f}, {"synth_pan_spread", 1}, {"synth_wave1", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1300}, {"synth_filter_env", 0.2f}, {"synth_attack", 0.002f}, {"synth_decay", 0.25f}, {"synth_sustain", 0.3f}, {"synth_release", 0.15f}, {"fx_delay", 0.3f}, {"fx_delay_sync", 4}, {"reverb_mix", 0.3f}, {"volume", 9.5f}});
constexpr auto kGArpBells = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 3}, {"arp_mode", 2}, {"arp_octaves", 2}, {"arp_gate", 0.9f}, {"modal_type", 3}, {"modal_hardness", 0.5f}, {"fx_delay", 0.25f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.4f}, {"volume", -7.5f}});
constexpr auto kGArpMarimba = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 1}, {"arp_mode", 2}, {"arp_octaves", 2}, {"arp_gate", 0.9f}, {"modal_type", 1}, {"modal_hardness", 0.45f}, {"modal_body", 0.7f}, {"reverb_mix", 0.3f}, {"volume", 3}});
constexpr auto kGArpClavinet = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 3}, {"arp_mode", 3}, {"arp_octaves", 1}, {"arp_gate", 0.4f}, {"modal_type", 8}, {"modal_hardness", 0.7f}, {"modal_position", 0.2f}, {"reverb_mix", 0.08f}, {"volume", 2}});
constexpr auto kGArpTines = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 1}, {"arp_mode", 2}, {"arp_octaves", 2}, {"arp_gate", 0.8f}, {"ep_bell", 0.6f}, {"fx_chorus", 0.3f}, {"fx_delay", 0.25f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.3f}});
constexpr auto kGArpHarp = std::to_array<V>({{"arp_on", 1}, {"arp_rate", 4}, {"arp_mode", 0}, {"arp_octaves", 3}, {"arp_gate", 0.9f}, {"modal_type", 7}, {"modal_hardness", 0.5f}, {"modal_position", 0.6f}, {"reverb_mix", 0.4f}, {"volume", -9}});
constexpr auto kGHeldSparkle = std::to_array<V>({{"arp_on", 1}, {"arp_hold", 1}, {"arp_rate", 4}, {"arp_mode", 3}, {"arp_octaves", 3}, {"arp_gate", 0.35f}, {"synth_wave1", 3}, {"synth_wave2", 3}, {"synth_osc2_semitones", 12}, {"synth_cutoff", 6000}, {"synth_attack", 0.002f}, {"synth_decay", 0.4f}, {"synth_sustain", 0}, {"synth_release", 0.3f}, {"synth_pan_spread", 1}, {"fx_delay", 0.3f}, {"fx_delay_sync", 3}, {"reverb_mix", 0.45f}, {"volume", 10}});
constexpr auto kGHeldBassPattern = std::to_array<V>({{"arp_on", 1}, {"arp_hold", 1}, {"arp_rate", 3}, {"arp_mode", 0}, {"arp_octaves", 1}, {"arp_gate", 0.5f}, {"synth_voice_mode", 1}, {"synth_filter_type", 1}, {"synth_cutoff", 380}, {"synth_resonance", 0.3f}, {"synth_filter_env", 0.3f}, {"synth_filter_decay", 0.14f}, {"synth_filter_sustain", 0.1f}, {"synth_sustain", 0.6f}, {"synth_release", 0.06f}, {"reverb_mix", 0.03f}, {"volume", 10.5f}});
constexpr auto kGStrummedNylon = std::to_array<V>({{"strum_time", 40}, {"modal_type", 7}, {"modal_hardness", 0.35f}, {"modal_position", 0.7f}, {"modal_decay", 0.5f}, {"reverb_mix", 0.2f}, {"volume", -1}});
constexpr auto kGStrummedSteel = std::to_array<V>({{"strum_time", 25}, {"modal_type", 7}, {"modal_hardness", 0.7f}, {"modal_position", 0.3f}, {"modal_decay", 0.6f}, {"reverb_mix", 0.18f}, {"volume", -1}});
constexpr auto kGSlowStrumPad = std::to_array<V>({{"strum_time", 120}, {"synth_cutoff", 1800}, {"synth_attack", 0.3f}, {"synth_sustain", 1}, {"synth_release", 1}, {"synth_unison", 3}, {"synth_spread", 12}, {"reverb_mix", 0.42f}, {"volume", -3}});
constexpr auto kGBowedVibes = std::to_array<V>({{"modal_type", 0}, {"modal_hardness", 0.1f}, {"modal_decay", 2}, {"modal_noise", 0}, {"modal_body", 0.8f}, {"reverb_mix", 0.4f}, {"volume", -7}});
constexpr auto kGFastMotorVibes = std::to_array<V>({{"modal_type", 0}, {"modal_tremolo", 0.7f}, {"modal_tremolo_rate", 8}, {"modal_hardness", 0.5f}, {"reverb_mix", 0.22f}});
constexpr auto kGFeltVibes = std::to_array<V>({{"modal_type", 0}, {"modal_hardness", 0.2f}, {"modal_noise", 0.05f}, {"reverb_type", 2}, {"reverb_mix", 0.25f}, {"volume", -5}});
constexpr auto kGVibesinaHall = std::to_array<V>({{"modal_type", 0}, {"modal_hardness", 0.35f}, {"modal_tremolo", 0.3f}, {"modal_tremolo_rate", 3.5f}, {"reverb_mix", 0.5f}, {"reverb_size", 0.9f}});
constexpr auto kGBassMarimba = std::to_array<V>({{"modal_type", 1}, {"modal_hardness", 0.25f}, {"modal_body", 1}, {"modal_decay", 1.6f}, {"reverb_mix", 0.3f}});
constexpr auto kGHardMarimba = std::to_array<V>({{"modal_type", 1}, {"modal_hardness", 0.75f}, {"modal_noise", 0.3f}, {"reverb_mix", 0.24f}});
constexpr auto kGBalafon = std::to_array<V>({{"modal_type", 1}, {"modal_hardness", 0.6f}, {"modal_noise", 0.6f}, {"modal_body", 0.8f}, {"modal_decay", 0.7f}, {"reverb_mix", 0.14f}, {"volume", 3.5f}});
constexpr auto kGSoftXylophone = std::to_array<V>({{"modal_type", 2}, {"modal_hardness", 0.12f}, {"reverb_mix", 0.3f}, {"volume", 5.5f}});
constexpr auto kGMusicBox = std::to_array<V>({{"modal_type", 3}, {"modal_hardness", 0.9f}, {"modal_decay", 0.5f}, {"modal_noise", 0.2f}, {"modal_position", 0.3f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.3f}});
constexpr auto kGCrystalBells = std::to_array<V>({{"modal_type", 3}, {"modal_hardness", 0.5f}, {"modal_decay", 1.6f}, {"reverb_mix", 0.55f}, {"reverb_size", 0.9f}, {"volume", -3.5f}});
constexpr auto kGToyPiano = std::to_array<V>({{"modal_type", 4}, {"modal_hardness", 0.85f}, {"modal_decay", 0.45f}, {"modal_noise", 0.4f}, {"reverb_mix", 0.14f}, {"tone", 2}, {"volume", 4}});
constexpr auto kGWarmCelesta = std::to_array<V>({{"modal_type", 4}, {"modal_hardness", 0.25f}, {"reverb_mix", 0.25f}});
constexpr auto kGThumbPiano = std::to_array<V>({{"modal_type", 5}, {"modal_hardness", 0.6f}, {"modal_decay", 0.5f}, {"modal_noise", 0.5f}, {"reverb_mix", 0.12f}});
constexpr auto kGKalimbainRain = std::to_array<V>({{"modal_type", 5}, {"modal_hardness", 0.4f}, {"fx_delay", 0.25f}, {"fx_delay_sync", 2}, {"reverb_mix", 0.4f}});
constexpr auto kGChurchBells = std::to_array<V>({{"modal_type", 6}, {"modal_hardness", 0.7f}, {"modal_decay", 1.8f}, {"modal_position", 0.7f}, {"reverb_mix", 0.6f}, {"reverb_size", 1}, {"volume", -5}});
constexpr auto kGSoftChimes = std::to_array<V>({{"modal_type", 6}, {"modal_hardness", 0.3f}, {"modal_noise", 0.05f}, {"reverb_mix", 0.45f}, {"volume", -4}});
constexpr auto kGClavinetWah = std::to_array<V>({{"modal_type", 8}, {"modal_hardness", 0.8f}, {"modal_position", 0.15f}, {"fx_phaser", 0.7f}, {"fx_phaser_rate", 2.5f}, {"reverb_mix", 0.08f}});
constexpr auto kGMutedClavinet = std::to_array<V>({{"modal_type", 8}, {"modal_hardness", 0.45f}, {"modal_decay", 0.4f}, {"modal_position", 0.4f}, {"reverb_mix", 0.06f}});
constexpr auto kGSpringHarp = std::to_array<V>({{"modal_type", 7}, {"modal_hardness", 0.7f}, {"modal_position", 0.2f}, {"reverb_type", 3}, {"reverb_mix", 0.4f}, {"volume", -5.5f}});
constexpr auto kGZither = std::to_array<V>({{"modal_type", 9}, {"modal_hardness", 0.8f}, {"modal_position", 0.12f}, {"reverb_mix", 0.2f}, {"volume", -4}});
// ---- World: sounds for the dream's ragas, maqamat, gamelan and koto, made from the instruments
// above. The tanpura and the shruti box are synth drones in their place (the tanpura's buzzing bridge
// is not modelled), the oud is the classical guitar plucked hard by the bridge, not a fretless model,
// and the hand drums are the drum kit's congas and bass drum, tuned and played softly.
constexpr auto kWTanpura = std::to_array<V>({{"synth_wave1", 0}, {"synth_wave2", 0}, {"synth_osc2_semitones", 12}, {"synth_osc2_mix", 0.35f}, {"synth_detune", 3}, {"synth_unison", 2}, {"synth_spread", 5}, {"synth_cutoff", 1900}, {"synth_resonance", 0.35f}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_attack", 0.9f}, {"synth_decay", 1}, {"synth_sustain", 1}, {"synth_release", 3.5f}, {"synth_lfo_rate", 0.25f}, {"synth_lfo_filter", 0.2f}, {"synth_vintage", 0.3f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.6f}, {"volume", -6}});
constexpr auto kWShrutiBox = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.32f}, {"synth_osc2_mix", 0.5f}, {"synth_detune", 6}, {"synth_cutoff", 1400}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_attack", 0.6f}, {"synth_sustain", 1}, {"synth_release", 2}, {"synth_tremolo", 0.08f}, {"synth_lfo_rate", 0.4f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.55f}, {"volume", -7}});
constexpr auto kWBambooFlute = std::to_array<V>({{"synth_wave1", 3}, {"synth_wave2", 2}, {"synth_osc2_mix", 0.18f}, {"synth_osc2_semitones", 12}, {"synth_noise", 0.12f}, {"synth_cutoff", 2600}, {"synth_filter_env", 0}, {"synth_attack", 0.12f}, {"synth_decay", 0.6f}, {"synth_sustain", 0.85f}, {"synth_release", 0.6f}, {"synth_vibrato", 0.1f}, {"synth_lfo_rate", 4.6f}, {"synth_lfo_delay", 0.9f}, {"reverb_mix", 0.38f}, {"reverb_size", 0.6f}, {"volume", -3}});
constexpr auto kWOud = std::to_array<V>({{"guitar_type", 0}, {"guitar_position", 0.12f}, {"guitar_touch", 0.8f}, {"guitar_decay", 0.55f}, {"guitar_body", 0.95f}, {"guitar_knock", 0.7f}, {"guitar_air", 0.35f}, {"guitar_noise", 0.1f}, {"reverb_mix", 0.22f}, {"reverb_size", 0.45f}});
constexpr auto kWKoto = std::to_array<V>({{"modal_type", 7}, {"modal_hardness", 0.75f}, {"modal_position", 0.12f}, {"modal_decay", 0.9f}, {"modal_noise", 0.25f}, {"reverb_mix", 0.3f}, {"volume", -4}});
constexpr auto kWSaron = std::to_array<V>({{"modal_type", 3}, {"modal_hardness", 0.55f}, {"modal_position", 0.45f}, {"modal_decay", 1.6f}, {"modal_noise", 0.2f}, {"reverb_mix", 0.3f}, {"volume", -3}});
constexpr auto kWBonang = std::to_array<V>({{"modal_type", 6}, {"modal_hardness", 0.4f}, {"modal_position", 0.5f}, {"modal_decay", 0.9f}, {"modal_body", 0.6f}, {"reverb_mix", 0.3f}, {"volume", -4}});
constexpr auto kWGong = std::to_array<V>({{"modal_type", 6}, {"modal_hardness", 0.15f}, {"modal_position", 0.6f}, {"modal_decay", 3.5f}, {"modal_noise", 0.05f}, {"reverb_mix", 0.4f}, {"reverb_size", 0.7f}, {"volume", -8}});
constexpr auto kWSingingBowl = std::to_array<V>({{"modal_type", 6}, {"modal_hardness", 0.08f}, {"modal_position", 0.35f}, {"modal_decay", 4}, {"modal_noise", 0}, {"modal_tremolo", 0.25f}, {"modal_tremolo_rate", 1.5f}, {"reverb_mix", 0.4f}, {"reverb_size", 0.7f}, {"volume", -7}});
constexpr auto kWHandDrums = std::to_array<V>({{"drum_kit", 5}, {"drum_tune", -2}, {"drum_ring", 0.9f}, {"drum_hardness", 0.2f}, {"reverb_mix", 0.18f}});
constexpr auto kWTablaTones = std::to_array<V>({{"drum_kit", 2}, {"drum_tune", 4}, {"drum_ring", 1.8f}, {"drum_hardness", 0.35f}, {"reverb_mix", 0.2f}});
constexpr auto kWFrameDrums = std::to_array<V>({{"drum_kit", 5}, {"drum_tune", -6}, {"drum_ring", 1.3f}, {"drum_hardness", 0.1f}, {"reverb_mix", 0.22f}});
constexpr auto kGSantur = std::to_array<V>({{"modal_type", 9}, {"modal_hardness", 0.7f}, {"modal_position", 0.2f}, {"modal_decay", 0.8f}, {"reverb_mix", 0.24f}, {"volume", -4}});
constexpr auto kGDampedCimbalom = std::to_array<V>({{"modal_type", 10}, {"modal_hardness", 0.5f}, {"modal_decay", 0.4f}, {"modal_damping", 1}, {"reverb_mix", 0.14f}});
constexpr auto kGRainonGlass = std::to_array<V>({{"particle_source", 2}, {"particle_density", 60}, {"particle_size", 40}, {"particle_spread", 30}, {"particle_scatter", 1}, {"particle_fade", 1.4f}, {"reverb_mix", 0.4f}});
constexpr auto kGWarmDust = std::to_array<V>({{"particle_source", 0}, {"particle_density", 24}, {"particle_size", 260}, {"particle_spread", 6}, {"particle_scatter", 0.7f}, {"particle_bloom", 0.5f}, {"particle_fade", 2.5f}, {"reverb_mix", 0.45f}});
constexpr auto kGBellMist = std::to_array<V>({{"particle_source", 1}, {"particle_density", 30}, {"particle_size", 700}, {"particle_spread", 4}, {"particle_shimmer", 0.1f}, {"particle_bloom", 0.8f}, {"particle_fade", 3}, {"reverb_mix", 0.5f}});
constexpr auto kGReedChoirCloud = std::to_array<V>({{"particle_source", 3}, {"particle_density", 36}, {"particle_size", 400}, {"particle_spread", 12}, {"particle_bloom", 1}, {"particle_fade", 2.5f}, {"reverb_mix", 0.5f}});
constexpr auto kGSand = std::to_array<V>({{"particle_source", 4}, {"particle_density", 90}, {"particle_size", 30}, {"particle_spread", 60}, {"particle_scatter", 1}, {"particle_fade", 0.8f}, {"reverb_mix", 0.3f}});
constexpr auto kGOctaveShimmer = std::to_array<V>({{"particle_source", 1}, {"particle_density", 26}, {"particle_size", 320}, {"particle_shimmer", 0.5f}, {"particle_spread", 3}, {"particle_bloom", 0.3f}, {"particle_fade", 2}, {"reverb_mix", 0.45f}});
constexpr auto kGSlowGlassRise = std::to_array<V>({{"particle_source", 2}, {"particle_density", 20}, {"particle_size", 600}, {"particle_spread", 4}, {"particle_bloom", 4}, {"particle_fade", 3}, {"reverb_mix", 0.5f}, {"volume", 12}});
constexpr auto kGSolarWind = std::to_array<V>({{"particle_source", 4}, {"particle_density", 48}, {"particle_size", 300}, {"particle_spread", 120}, {"particle_scatter", 1}, {"particle_bloom", 1.5f}, {"particle_fade", 3}, {"reverb_mix", 0.55f}, {"volume", 5}});
constexpr auto kGTinyChimes = std::to_array<V>({{"particle_source", 1}, {"particle_density", 6}, {"particle_size", 240}, {"particle_shimmer", 0.7f}, {"particle_spread", 2}, {"particle_fade", 2}, {"reverb_mix", 0.5f}});
constexpr auto kGDustStorm = std::to_array<V>({{"particle_source", 3}, {"particle_density", 120}, {"particle_size", 60}, {"particle_spread", 200}, {"particle_scatter", 1}, {"particle_fade", 1}, {"reverb_mix", 0.3f}});
constexpr auto kGEchoMotes = std::to_array<V>({{"particle_source", 0}, {"particle_density", 8}, {"particle_size", 120}, {"particle_shimmer", 0.2f}, {"fx_delay", 0.4f}, {"fx_delay_sync", 2}, {"fx_delay_feedback", 0.55f}, {"reverb_mix", 0.4f}});
constexpr auto kGPlateCloud = std::to_array<V>({{"particle_source", 1}, {"particle_density", 18}, {"particle_size", 300}, {"reverb_type", 1}, {"reverb_mix", 0.6f}, {"reverb_decay", 4}, {"volume", -5}});
constexpr auto kGLongLiveCloud = std::to_array<V>({{"particle_source", 5}, {"particle_density", 30}, {"particle_size", 500}, {"particle_spread", 4}, {"particle_scatter", 1}, {"particle_bloom", 1}, {"particle_fade", 3}, {"particle_region", 4}, {"reverb_mix", 0.5f}});
constexpr auto kGShatteredLive = std::to_array<V>({{"particle_source", 5}, {"particle_density", 70}, {"particle_size", 60}, {"particle_spread", 60}, {"particle_scatter", 1}, {"particle_shimmer", 0.3f}, {"particle_fade", 1.2f}, {"particle_region", 1}, {"reverb_mix", 0.3f}});
constexpr auto kGOctaveLive = std::to_array<V>({{"particle_source", 5}, {"particle_density", 32}, {"particle_size", 300}, {"particle_shimmer", 0.6f}, {"particle_scatter", 0.9f}, {"particle_bloom", 0.4f}, {"particle_fade", 2.5f}, {"reverb_mix", 0.5f}});
constexpr auto kGFrenchMusette = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0}, {"synth_cutoff", 2400}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.022f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 3}, {"synth_spread", 26}, {"synth_detune", 0}, {"reverb_mix", 0.16f}, {"reverb_size", 0.3f}, {"volume", -8}});
constexpr auto kGParisCafe = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0}, {"synth_cutoff", 2400}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.022f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 3}, {"synth_spread", 22}, {"synth_detune", 0}, {"synth_tremolo", 0.12f}, {"synth_lfo_rate", 5.2f}, {"synth_lfo_delay", 0.6f}, {"reverb_type", 2}, {"reverb_mix", 0.2f}, {"volume", -8}});
constexpr auto kGItalianFolk = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 3400}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.022f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 3}, {"synth_spread", 20}, {"synth_osc2_semitones", 12}, {"reverb_mix", 0.14f}, {"volume", -6}});
constexpr auto kGIrishBox = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.2f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 3000}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.012f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 2}, {"synth_spread", 18}, {"reverb_mix", 0.12f}, {"reverb_size", 0.25f}, {"volume", -5}});
constexpr auto kGScottishDanceBand = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 2400}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.012f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 3}, {"synth_spread", 14}, {"synth_osc2_semitones", -12}, {"reverb_mix", 0.14f}, {"volume", -6}});
constexpr auto kGConjunto = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.18f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 3800}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.012f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 2}, {"synth_spread", 16}, {"synth_osc2_semitones", 12}, {"reverb_type", 3}, {"reverb_mix", 0.14f}, {"volume", -4.5f}});
constexpr auto kGCajunSqueezebox = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.16f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 4200}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.01f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 2}, {"synth_spread", 12}, {"synth_drive", 0.15f}, {"reverb_mix", 0.08f}, {"volume", -4}});
constexpr auto kGBalkanBellows = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 3600}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.008f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.04f}, {"synth_unison", 3}, {"synth_spread", 18}, {"synth_drive", 0.1f}, {"reverb_mix", 0.1f}, {"volume", -4.5f}});
constexpr auto kGKlezmerAccordion = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 2400}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.022f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_voice_mode", 2}, {"synth_unison", 2}, {"synth_spread", 14}, {"synth_glide", 0.03f}, {"synth_vibrato", 0.1f}, {"synth_lfo_rate", 5.8f}, {"synth_lfo_delay", 0.35f}, {"reverb_mix", 0.18f}});
constexpr auto kGPolkaBand = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 2800}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.022f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 3}, {"synth_spread", 12}, {"synth_osc2_semitones", -12}, {"reverb_mix", 0.12f}, {"volume", -6}});
constexpr auto kGBayan = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 2000}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.03f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 2}, {"synth_spread", 4}, {"synth_osc2_semitones", -12}, {"reverb_mix", 0.24f}, {"reverb_size", 0.5f}, {"volume", -4.5f}});
constexpr auto kGTangoBandoneon = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1500}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.8f}, {"synth_attack", 0.02f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_unison", 2}, {"synth_spread", 6}, {"synth_osc2_semitones", -12}, {"reverb_type", 2}, {"reverb_mix", 0.18f}, {"volume", -5.5f}});
constexpr auto kGTangoNuevo = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1700}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.9f}, {"synth_attack", 0.028f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_unison", 2}, {"synth_spread", 5}, {"synth_osc2_semitones", -12}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}, {"volume", -5.5f}});
constexpr auto kGConcertina = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_osc2_mix", 0}, {"synth_cutoff", 3200}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.022f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 2}, {"synth_spread", 8}, {"reverb_mix", 0.14f}, {"reverb_size", 0.2f}, {"volume", -8}});
constexpr auto kGVillageHarmonium = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1800}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.05f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.12f}, {"synth_unison", 2}, {"synth_spread", 6}, {"synth_osc2_semitones", -12}, {"reverb_mix", 0.26f}, {"reverb_size", 0.5f}, {"volume", -5.5f}});
constexpr auto kGSeaShanty = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.2f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 2400}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.022f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 3}, {"synth_spread", 20}, {"synth_vintage", 0.5f}, {"synth_drive", 0.1f}, {"reverb_mix", 0.08f}, {"volume", -4}});
constexpr auto kGJazzCassotto = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1300}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.028f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_unison", 1}, {"synth_detune", 2}, {"reverb_type", 2}, {"reverb_mix", 0.16f}, {"volume", -5}});
constexpr auto kGBebopAccordion = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1800}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.012f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_voice_mode", 2}, {"synth_osc2_mix", 0.2f}, {"synth_detune", 1}, {"synth_glide", 0.01f}, {"reverb_type", 2}, {"reverb_mix", 0.12f}});
constexpr auto kGGypsySwing = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 2800}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.014f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 2}, {"synth_spread", 5}, {"reverb_type", 2}, {"reverb_mix", 0.14f}, {"volume", -5.5f}});
constexpr auto kGBossaAccordion = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1100}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.35f}, {"synth_attack", 0.04f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_unison", 2}, {"synth_spread", 4}, {"reverb_mix", 0.22f}, {"volume", -5.5f}});
constexpr auto kGForroSanfona = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 3200}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.012f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 2}, {"synth_spread", 9}, {"reverb_mix", 0.1f}, {"volume", -5.5f}});
constexpr auto kGBalladReeds = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1200}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.09f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.2f}, {"synth_unison", 2}, {"synth_spread", 4}, {"synth_tremolo", 0.06f}, {"synth_lfo_rate", 4.8f}, {"synth_lfo_delay", 1}, {"reverb_type", 1}, {"reverb_mix", 0.26f}, {"volume", -5.5f}});
constexpr auto kGBigBandReeds = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.22f}, {"synth_filter_type", 1}, {"synth_cutoff", 2100}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.028f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_unison", 3}, {"synth_spread", 8}, {"synth_osc2_semitones", 12}, {"synth_osc2_mix", 0.3f}, {"reverb_mix", 0.2f}, {"volume", -6.5f}});
constexpr auto kGChromaticMaster = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.24f}, {"synth_osc2_mix", 0.5f}, {"synth_cutoff", 2600}, {"synth_key_track", 0.6f}, {"synth_filter_env", 0}, {"synth_velocity", 0.55f}, {"synth_attack", 0.022f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.06f}, {"synth_unison", 3}, {"synth_spread", 7}, {"synth_osc2_semitones", -12}, {"synth_sub", 0.2f}, {"reverb_mix", 0.22f}, {"volume", -6.5f}});
constexpr auto kGOboeRegister = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 2400}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.028f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_osc2_semitones", 12}, {"synth_osc2_mix", 0.35f}, {"reverb_type", 2}, {"reverb_mix", 0.14f}, {"volume", -6}});
constexpr auto kGBassoonRegister = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 900}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.028f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_osc2_semitones", -12}, {"synth_osc2_mix", 1}, {"reverb_type", 2}, {"reverb_mix", 0.14f}, {"volume", -5.5f}});
constexpr auto kGModernJazzAccordion = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1500}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.028f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_unison", 1}, {"synth_detune", 1}, {"reverb_type", 1}, {"reverb_mix", 0.24f}, {"reverb_decay", 1.8f}, {"volume", -3}});
constexpr auto kGBlueNoteReeds = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 1300}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.028f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.07f}, {"synth_voice_mode", 2}, {"synth_osc2_mix", 0.3f}, {"synth_detune", 2}, {"synth_vibrato", 0.1f}, {"synth_lfo_rate", 5}, {"synth_lfo_delay", 0.7f}, {"synth_glide", 0.02f}, {"reverb_mix", 0.2f}});
constexpr auto kGStradellaBass = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 800}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.015f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.05f}, {"chord_follow", 1}, {"synth_osc2_semitones", -12}, {"synth_osc2_mix", 0.7f}, {"synth_voice_mode", 1}, {"reverb_mix", 0.1f}, {"volume", 4}});
constexpr auto kGOomPahBass = std::to_array<V>({{"synth_wave1", 1}, {"synth_wave2", 1}, {"synth_pulse_width", 0.3f}, {"synth_filter_type", 1}, {"synth_cutoff", 800}, {"synth_key_track", 0.7f}, {"synth_filter_env", 0}, {"synth_velocity", 0.5f}, {"synth_attack", 0.012f}, {"synth_decay", 0.2f}, {"synth_sustain", 1}, {"synth_release", 0.05f}, {"chord_follow", 2}, {"arp_on", 1}, {"arp_rate", 0}, {"arp_mode", 0}, {"arp_gate", 0.45f}, {"synth_osc2_semitones", -12}, {"synth_osc2_mix", 0.7f}, {"synth_voice_mode", 1}, {"reverb_mix", 0.1f}, {"volume", 5}});
constexpr auto kLMusetteBass = std::to_array<PresetLayer>({{kLower, "Stradella Bass", 0, 0, 0, 59}});
constexpr auto kLWaltzforTwoHands = std::to_array<PresetLayer>({{kLower, "Oom-Pah Bass", 0, 0, 0, 59}});
constexpr auto kLTangoDuo = std::to_array<PresetLayer>({{kLower, "Studio Grand", -4, 0, 0, 59}});
constexpr auto kLAccordionNylon = std::to_array<PresetLayer>({{kCoupled, "Strummed Nylon", -6, 0, 0, 0}});
constexpr auto kLJazzAccordionTrio = std::to_array<PresetLayer>({{kLower, "Walking Follow", 0, 0, 0, 59}});
constexpr auto kLAccordionVibes = std::to_array<PresetLayer>({{kCoupled, "Vibes with Motor", -8, 0, 0, 0}});
constexpr auto kLGypsyAccordionGuitar = std::to_array<PresetLayer>({{kCoupled, "Strummed Steel", -8, 0, 0, 0}});
constexpr auto kLGrandVelvet = std::to_array<PresetLayer>({{kCoupled, "Velvet Pad", -9, 0, 0, 0}});
constexpr auto kLGrandCathedralPad = std::to_array<PresetLayer>({{kCoupled, "Cathedral Pad", -9, 0, 0, 0}});
constexpr auto kLGrandHallChoir = std::to_array<PresetLayer>({{kCoupled, "Hall Choir", -9, 0, 0, 0}});
constexpr auto kLGrandVibes = std::to_array<PresetLayer>({{kCoupled, "Vibraphone", -8, 0, 0, 0}});
constexpr auto kLGrandBells = std::to_array<PresetLayer>({{kCoupled, "Crystal Bells", -10, 0, 0, 0}});
constexpr auto kLFeltGlassPad = std::to_array<PresetLayer>({{kCoupled, "Glass Pad", -9, 0, 0, 0}});
constexpr auto kLTinesSilk = std::to_array<PresetLayer>({{kCoupled, "Silk Strings", -8, 0, 0, 0}});
constexpr auto kLReedBrass = std::to_array<PresetLayer>({{kCoupled, "Section Brass", -8, 0, 0, 0}});
constexpr auto kLOrganChoir = std::to_array<PresetLayer>({{kCoupled, "Aah Voices", -7, 0, 0, 0}});
constexpr auto kLOrganGrand = std::to_array<PresetLayer>({{kCoupled, "Concert Grand Bright", -5, 0, 0, 0}});
constexpr auto kLHarpChoir = std::to_array<PresetLayer>({{kCoupled, "Hall Choir", -9, 0, 0, 0}});
constexpr auto kLMarimbaPad = std::to_array<PresetLayer>({{kCoupled, "Morning Haze", -9, 0, 0, 0}});
constexpr auto kLBassGrand = std::to_array<PresetLayer>({{kLower, "Round Mono", 0, 0, 0, 47}});
constexpr auto kLFingerBassTines = std::to_array<PresetLayer>({{kLower, "Finger Bass", 0, 0, 0, 47}});
constexpr auto kLBassOrgan = std::to_array<PresetLayer>({{kLower, "Soft Sub", 0, 0, 0, 47}});
constexpr auto kLPadLeftLeadRight = std::to_array<PresetLayer>({{kLower, "Warm Blanket", -3, 0, 0, 59}});
constexpr auto kLStringsLeftPianoRight = std::to_array<PresetLayer>({{kLower, "Silk Strings", -3, 0, 0, 59}});
constexpr auto kLArpLeftGrandRight = std::to_array<PresetLayer>({{kLower, "Running Eighths", -4, 0, 0, 59}});
constexpr auto kLWideUnisonKeys = std::to_array<PresetLayer>({{kCoupled, "Soft Digital Keys", -6, 0.4, 0, 0}});
constexpr auto kLFrozenHarp = std::to_array<PresetLayer>({{kCoupled, "Long Live Cloud", -3, 0, 0, 0}});
constexpr auto kLFrozenFelt = std::to_array<PresetLayer>({{kCoupled, "Shattered Live", -5, 0, 0, 0}});
constexpr auto kLFrozenOrgan = std::to_array<PresetLayer>({{kCoupled, "Octave Live", -4, 0, 0, 0}});
constexpr auto kLMalletTrio = std::to_array<PresetLayer>({{kCoupled, "Soft Marimba", -5, 0, 0, 0}, {kLower, "Soft Sub", -2, 0, 0, 47}});
constexpr auto kLBalladGrandStrings = std::to_array<PresetLayer>({{kCoupled, "Eighties Strings", -10, 0, 0, 0}});
constexpr auto kLBalladWarmTines = std::to_array<PresetLayer>({{kCoupled, "Warm Blanket", -10, 0, 0, 0}, {kLower, "Soft Sub", -3, 0, 0, 47}});
constexpr auto kLBalladFeltChoir = std::to_array<PresetLayer>({{kCoupled, "Aah Voices", -11, 0, 0, 0}});
constexpr auto kLBalladSingersGrand = std::to_array<PresetLayer>({{kCoupled, "Open Sky", -13, 0, 0, 0}});
constexpr auto kLBalladOrganBed = std::to_array<PresetLayer>({{kCoupled, "Quiet Ballad Bars", -8, 0, 0, 0}});
constexpr auto kLBalladBigFinish = std::to_array<PresetLayer>({{kCoupled, "Cathedral Pad", -7, 0, 0, 0}, {kPedal, "Pedal Sixteen", -3, 0, 0, 0}});
constexpr auto kLGospelChurchBand = std::to_array<PresetLayer>({{kCoupled, "Soul Stack", -5, 0, 0, 0}});
constexpr auto kLGospelPraiseOrgan = std::to_array<PresetLayer>({{kLower, "Round Mono", -2, 0, 0, 47}});
constexpr auto kLGospelQuietPrayer = std::to_array<PresetLayer>({{kCoupled, "Warm Tine Ballad", -7, 0, 0, 0}});
constexpr auto kLGospelChoirStand = std::to_array<PresetLayer>({{kCoupled, "Hall Choir", -6, 0, 0, 0}, {kLower, "Concert Grand Bright", -3, 0, 0, 59}});
constexpr auto kLGospelShoutBand = std::to_array<PresetLayer>({{kLower, "Walking Follow", -2, 0, 0, 59}});
constexpr auto kLGospelTinesRotary = std::to_array<PresetLayer>({{kCoupled, "Quiet Ballad Bars", -8, 0, 0, 0}});
constexpr auto kL80sPowerBallad = std::to_array<PresetLayer>({{kCoupled, "Eighties Strings", -7, 0, 0, 0}});
constexpr auto kL80sStadiumRock = std::to_array<PresetLayer>({{kLower, "Eighties Sequence Bass", -2, 0, 0, 47}});
constexpr auto kL80sBrightPoly = std::to_array<PresetLayer>({{kLower, "Running Eighths", -5, 0, 0, 59}});
constexpr auto kL80sDanceFloor = std::to_array<PresetLayer>({{kCoupled, "Hollow Poly", -9, 0, 0, 0}, {kLower, "Bouncy Mono", -2, 0, 0, 47}});
constexpr auto kL80sElectricLove = std::to_array<PresetLayer>({{kCoupled, "Silver Lining", -10, 0, 0, 0}});
constexpr auto kL80sSynthSolo = std::to_array<PresetLayer>({{kLower, "Velvet Pad", -3, 0, 0, 59}});
constexpr auto kL80sNightDrive = std::to_array<PresetLayer>({{kLower, "Pattern Bass", -2, 0, 0, 47}, {kCoupled, "Eighties Strings", -11, 0, 0, 0}});
constexpr auto kLFilmVastPiano = std::to_array<PresetLayer>({{kCoupled, "Deep Current", -11, 0, 0, 0}});
constexpr auto kLFilmSuspense = std::to_array<PresetLayer>({{kCoupled, "Metal Plates", -14, 0, 0, 0}});
constexpr auto kLFilmWonder = std::to_array<PresetLayer>({{kCoupled, "High Violins", -8, 0, 0, 0}, {kLower, "Concert Harp", -3, 0, 0, 59}});
constexpr auto kLFilmElegy = std::to_array<PresetLayer>({{kLower, "Cello Section", -4, 0, 0, 59}});
constexpr auto kLFilmRisingTide = std::to_array<PresetLayer>({{kCoupled, "Hall Choir", -9, 0, 0, 0}});
constexpr auto kLFilmMemory = std::to_array<PresetLayer>({{kCoupled, "Long Live Cloud", -5, 0, 0, 0}});
constexpr auto kLFilmEpicBrass = std::to_array<PresetLayer>({{kCoupled, "Cello Section", -6, 0, 0, 0}, {kPedal, "Pedal Sixteen", -5, 0, 0, 0}});
constexpr auto kLJazzPianoTrio = std::to_array<PresetLayer>({{kLower, "Walking Follow", -1, 0, 0, 59}});
constexpr auto kLJazzOrganTrio = std::to_array<PresetLayer>({{kPedal, "Upright Bass Synth", -1, 0, 0, 47}});
constexpr auto kLJazzVibesQuartet = std::to_array<PresetLayer>({{kLower, "Night Club Tine", -3, 0, 0, 59}});
constexpr auto kLJazzFusionKeys = std::to_array<PresetLayer>({{kLower, "Finger Bass", -2, 0, 0, 47}});
constexpr auto kLJazzLateSet = std::to_array<PresetLayer>({{kCoupled, "Felt Vibes", -11, 0, 0, 0}});
constexpr auto kLJazzBossaKeys = std::to_array<PresetLayer>({{kCoupled, "Strummed Nylon", -8, 0, 0, 0}});
constexpr auto kLJazzBigBandPiano = std::to_array<PresetLayer>({{kCoupled, "Big Band Reeds", -11, 0, 0, 0}});

constexpr auto kVMusetteBass = std::to_array<V>({{"volume", -6.5f}});
constexpr auto kVWaltzforTwoHands = std::to_array<V>({{"volume", -6}});
constexpr auto kVTangoDuo = std::to_array<V>({{"volume", -4.5f}});
constexpr auto kVAccordionNylon = std::to_array<V>({{"volume", -6}});
constexpr auto kVJazzAccordionTrio = std::to_array<V>({{"volume", -5}});
constexpr auto kVGypsyAccordionGuitar = std::to_array<V>({{"volume", -5}});
constexpr auto kVGospelPraiseOrgan = std::to_array<V>({{"volume", 0.5f}});
constexpr auto kVGospelShoutBand = std::to_array<V>({{"volume", -1.5f}});
constexpr auto kVFilmElegy = std::to_array<V>({{"volume", -3}});
constexpr auto kVFilmMemory = std::to_array<V>({{"volume", 14}});
constexpr auto kVFilmEpicBrass = std::to_array<V>({{"volume", -5.5f}});
constexpr auto kVJazzLateSet = std::to_array<V>({{"volume", -4}});
constexpr auto kVGospelQuietPrayer = std::to_array<V>({{"volume", 3}});
constexpr auto kV80sPowerBallad = std::to_array<V>({{"volume", 2.5f}});
constexpr auto kV80sDanceFloor = std::to_array<V>({{"volume", 2.5f}});
// ---- Studio Tools ---------------------------------------------------------------------------------
constexpr std::array kAnechoic = std::to_array<V>({{"reverb_mix", 0.0f}, {"mechanical_noise", 0.0f}, {"hammer_knock", 0.0f}});
constexpr std::array kDryStrings = std::to_array<V>({{"reverb_mix", 0.0f}, {"soundboard_body", 0.0f}, {"sympathetic", 0.0f}, {"mechanical_noise", 0.0f}, {"hammer_knock", 0.0f}, {"volume", 6.0f}});

#define P(name, cat, desc, tags, inst, values) Preset{name, cat, desc, tags, inst, values}
#define T(name, cat, desc, tags, inst, base, values, layers) Preset{name, cat, desc, tags, inst, values, base, layers}
#define L(name, desc, tags, inst, base, values, layers) Preset{name, "Layers & Splits", desc, tags, inst, values, base, layers}
constexpr std::array kPresets = std::to_array<Preset>({
    P("Concert Grand", "Grand Pianos", "Nine-foot concert grand on stage, balanced and articulate.", "classical,balanced,stage", kAcoustic, kConcert),
    P("Concert Grand Bright", "Grand Pianos", "The concert grand with harder, freshly voiced hammers.", "bright,pop,present", kAcoustic, kConcertBright),
    P("Midnight Grand", "Grand Pianos", "Close and full, with a wide range from a whisper to a shout.", "studio,close,dynamic,full", kAcoustic, kMidnightGrand),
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
    P("Player's Bench", "Grand Pianos", "The concert grand as you hear it from the keys.", "concert,close,player", kAcoustic, kGPlayersBench),
    P("Inside the Lid", "Grand Pianos", "Microphones over the strings: bright, wide and detailed.", "close,bright,pop,studio", kAcoustic, kGInsidetheLid),
    P("Fifth Row", "Grand Pianos", "From the good seats: blended, with the room around it.", "concert,hall,classical", kAcoustic, kGFifthRow),
    P("Back of the Hall", "Grand Pianos", "From far away: soft-edged and full of air.", "hall,distant,ambient", kAcoustic, kGBackoftheHall),
    P("Bass Side Mic", "Grand Pianos", "Moved towards the low strings: round and heavy.", "close,warm,dark", kAcoustic, kGBassSideMic),
    P("Treble Side Mic", "Grand Pianos", "Moved towards the high strings: clear and singing.", "close,bright,clear", kAcoustic, kGTrebleSideMic),
    P("Plate Grand", "Grand Pianos", "The classic record sound: a grand through a plate.", "plate,studio,pop,record", kAcoustic, kGPlateGrand),
    P("Chamber Grand Room", "Grand Pianos", "A grand in a small hard room, close and warm.", "chamber,room,warm", kAcoustic, kGChamberGrandRoom),
    P("Taped Grand", "Grand Pianos", "Warm and slightly compressed, like an old session.", "tape,warm,vintage,record", kAcoustic, kGTapedGrand),
    P("Compressed Pop Grand", "Grand Pianos", "Even and forward: sits on top of a band.", "pop,compressed,bright,band", kAcoustic, kGCompressedPopGrand),
    P("Nine Foot Thunder", "Grand Pianos", "Heavy hammers, long strings and a big board.", "big,power,dark,bass", kAcoustic, kGNineFootThunder),
    P("Glass Treble Grand", "Grand Pianos", "Light bass and a clear, ringing top.", "bright,clear,treble", kAcoustic, kGGlassTrebleGrand),
    P("Velvet Hammers", "Grand Pianos", "Heavily needled felt: dark and speaking softly.", "soft,warm,dark,ballad", kAcoustic, kGVelvetHammers),
    P("Recital Hall", "Grand Pianos", "A well-voiced piano in a medium hall.", "classical,hall,balanced", kAcoustic, kGRecitalHall),
    P("Cathedral Grand", "Grand Pianos", "A piano in a stone nave, with a long tail.", "cathedral,reverb,big,ambient", kAcoustic, kGCathedralGrand),
    P("Rehearsal Room", "Grand Pianos", "Dry and honest: nothing to hide behind.", "dry,room,practice", kAcoustic, kGRehearsalRoom),
    P("Sparkling Grand", "Grand Pianos", "Hard hammers and tight voicing for fast pop lines.", "bright,pop,sparkle", kAcoustic, kGSparklingGrand),
    P("Broad Bass Grand", "Grand Pianos", "Extra weight below middle C.", "big,bass,warm", kAcoustic, kGBroadBassGrand),
    P("Late Night Grand", "Grand Pianos", "Quiet, soft and close, for one person listening.", "soft,intimate,night", kAcoustic, kGLateNightGrand),
    P("Open Lid Studio", "Grand Pianos", "Direct and full, in a good tracking room.", "studio,direct,band", kAcoustic, kGOpenLidStudio),

    P("Studio Upright", "Uprights & Vintage", "Well-kept upright, close-miked: punchy and focused.", "upright,studio,focused", kAcoustic, kStudioUpright),
    P("Parlour Upright", "Uprights & Vintage", "Small home upright with a boxy body.", "upright,home,boxy", kAcoustic, kParlour),
    P("Old Upright", "Uprights & Vintage", "Tired strings, drifting unisons, worn felts.", "upright,vintage,detuned,lofi", kAcoustic, kOldUpright),
    P("Honky Tonk", "Uprights & Vintage", "Wildly detuned unisons and a short, bright sustain.", "honky tonk,detuned,ragtime", kAcoustic, kHonkyTonk),
    P("Saloon", "Uprights & Vintage", "Bar-room upright: bright, loose and a little out of tune.", "saloon,western,detuned", kAcoustic, kSaloon),
    P("Practice Upright", "Uprights & Vintage", "Upright with the practice rail engaged: soft and muffled.", "upright,soft,muted,practice", kAcoustic, kPractice),
    P("Kitchen Upright", "Uprights & Vintage", "An old family piano against a wall.", "upright,home,warm", kAcoustic, kGKitchenUpright),
    P("Church Hall Upright", "Uprights & Vintage", "A tired upright in a big empty room.", "upright,hall,vintage", kAcoustic, kGChurchHallUpright),
    P("Bright Studio Upright", "Uprights & Vintage", "A tight, percussive upright for rock records.", "upright,bright,rock,record", kAcoustic, kGBrightStudioUpright),
    P("Tack Piano", "Uprights & Vintage", "Hard tacks in the hammers: bright and rattly.", "upright,tack,ragtime,bright", kAcoustic, kGTackPiano),
    P("Music Room Upright", "Uprights & Vintage", "Well kept, gentle and in tune.", "upright,soft,home", kAcoustic, kGMusicRoomUpright),
    P("Attic Upright", "Uprights & Vintage", "Out of use for years: dusty, soft and drifting.", "upright,lofi,vintage,detuned", kAcoustic, kGAtticUpright),
    P("Lo-Fi Upright", "Uprights & Vintage", "Narrow, dark and worn, as if sampled from vinyl.", "upright,lofi,hiphop,dark", kAcoustic, kGLoFiUpright),
    P("Mountain Cabin Upright", "Uprights & Vintage", "Wood all around, and a slow-fading room.", "upright,wood,warm,room", kAcoustic, kGMountainCabinUpright),
    P("Pub Singalong", "Uprights & Vintage", "Loud, loose and a bit sharp on top.", "upright,pub,detuned,bright", kAcoustic, kGPubSingalong),
    P("Old Spinet", "Uprights & Vintage", "A small low piano with a thin, sweet voice.", "small,spinet,home", kAcoustic, kGOldSpinet),

    P("Midnight Felt", "Felt & Creative", "Felt that keeps its treble: soft and close, and clear at the top.", "felt,muted,intimate,close,clear", kAcoustic, kMidnightFelt),
    P("Felt Piano", "Felt & Creative", "Muted felt piano: soft, breathy and close.", "felt,muted,intimate,lofi", kAcoustic, kFelt),
    P("Ambient Felt", "Felt & Creative", "Felt piano floating in a long, dark reverb.", "felt,ambient,reverb,soft", kAcoustic, kAmbientFelt),
    P("Lullaby", "Felt & Creative", "Gentle, round and resonant.", "soft,warm,sympathetic", kAcoustic, kLullaby),
    P("Dream Hall", "Felt & Creative", "Every string open, long sustain, huge space.", "ambient,sympathetic,reverb,wide", kAcoustic, kDreamHall),
    P("Bell Grand", "Felt & Creative", "Extremely stiff strings struck near the end: metallic, bell-like.", "bell,metallic,experimental", kAcoustic, kBellGrand),
    P("Pure Strings", "Felt & Creative", "Perfectly harmonic, perfectly tuned strings: an impossible piano.", "harmonic,synthetic,experimental", kAcoustic, kPureStrings),
    P("Wide Open", "Felt & Creative", "Extra-wide stereo with open sympathetic resonance.", "wide,stereo,resonant", kAcoustic, kWideOpen),
    P("Paper Felt", "Felt & Creative", "Felt with a sheet of paper in front of the strings.", "felt,buzz,prepared,soft", kAcoustic, kGPaperFelt),
    P("Wool Blanket", "Felt & Creative", "Muffled and close, as if played under a blanket.", "felt,muted,dark,sleep", kAcoustic, kGWoolBlanket),
    P("Felt in Tape", "Felt & Creative", "A felt piano that has been through old tape.", "felt,tape,lofi,warm", kAcoustic, kGFeltinTape),
    P("Felt Plate", "Felt & Creative", "Felt and a long plate: slow music for film.", "felt,plate,film,ambient", kAcoustic, kGFeltPlate),
    P("Snow Piano", "Felt & Creative", "Far away and very soft, with a long tail.", "soft,ambient,winter,distant", kAcoustic, kGSnowPiano),
    P("Metal Prepared", "Felt & Creative", "Screws between the strings: gamelan-like clangs.", "prepared,metallic,experimental", kAcoustic, kGMetalPrepared),
    P("Dampened Strings", "Felt & Creative", "Hand on the strings: short, dark plucks.", "prepared,muted,percussive", kAcoustic, kGDampenedStrings),
    P("Long Sustain Piano", "Felt & Creative", "Strings that do not want to stop ringing.", "sustain,ambient,film", kAcoustic, kGLongSustainPiano),
    P("Ghost Grand", "Felt & Creative", "A distant piano behind a wall of reverb.", "ambient,distant,film,dark", kAcoustic, kGGhostGrand),
    P("Glass Harp Piano", "Felt & Creative", "Very stiff strings, struck softly: a bowl of glass.", "bell,glass,ambient,metallic", kAcoustic, kGGlassHarpPiano),

    P("Fortepiano", "Early Keyboards", "Viennese fortepiano c. 1800: light leather hammers, quick decay, A = 430 Hz.", "classical,period,mozart,beethoven", kAcoustic, kFortepiano),
    P("Harpsichord 8'", "Early Keyboards", "Two 8' choirs plucked by quills, A = 415 Hz.", "baroque,bach,plucked", kAcoustic, kHarpsichord),
    P("Harpsichord Single 8'", "Early Keyboards", "One register: a single string on every key, plain and clear.", "baroque,bach,plucked,single", kAcoustic, kHarpsichordSingle),
    P("Harpsichord 8' + 4'", "Early Keyboards", "Full registration with the bright 4' octave choir.", "baroque,plucked,bright,full", kAcoustic, kHarpsichord84),
    P("Lute Stop", "Early Keyboards", "Harpsichord with the buff stop: muted, lute-like plucks.", "baroque,plucked,muted,lute", kAcoustic, kLute),
    P("Mozart Fortepiano", "Early Keyboards", "Light and quick, in a salon.", "fortepiano,classical,viennese", kAcoustic, kGMozartFortepiano),
    P("Square Piano", "Early Keyboards", "A small table piano: thin, sweet and quiet.", "fortepiano,square,antique", kAcoustic, kGSquarePiano),
    P("Harpsichord in Church", "Early Keyboards", "Two choirs of strings in a resonant stone space.", "harpsichord,baroque,church", kAcoustic, kGHarpsichordinChurch),
    P("Virginal", "Early Keyboards", "A small, plain plucked box, close to the ear.", "harpsichord,virginal,renaissance", kAcoustic, kGVirginal),
    P("Clavichord", "Early Keyboards", "The quietest keyboard: thin, private and alive.", "clavichord,baroque,intimate", kAcoustic, kGClavichord),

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
    P("Warm Tine Ballad", "Electric Pianos", "Round, with a little chorus and no bark.", "tine,warm,ballad,soft", kElectric, kGWarmTineBallad),
    P("Bright Pop Tine", "Electric Pianos", "Bell on top, tight on the bottom.", "tine,bright,pop,80s", kElectric, kGBrightPopTine),
    P("Driven Stage Tine", "Electric Pianos", "Played hard through a small amp.", "tine,drive,rock,band", kElectric, kGDrivenStageTine),
    P("Slow Pan Tine", "Electric Pianos", "The tremolo moves the sound from side to side.", "tine,tremolo,stereo,classic", kElectric, kGSlowPanTine),
    P("Plate Tine", "Electric Pianos", "Studio tines through a long plate.", "tine,plate,studio,ballad", kElectric, kGPlateTine),
    P("Spring Tine", "Electric Pianos", "A guitar amp's spring tank behind the tines.", "tine,spring,vintage,surf", kElectric, kGSpringTine),
    P("Tape Echo Tine", "Electric Pianos", "Dotted echoes, in time with the tempo.", "tine,echo,delay,tape", kElectric, kGTapeEchoTine),
    P("Velvet Tine", "Electric Pianos", "Soft tips and a dark amp, for late sets.", "tine,dark,jazz,soft", kElectric, kGVelvetTine),
    P("Bell Tine Ballad", "Electric Pianos", "Almost all bell: glassy and wide.", "tine,bell,glass,ballad", kElectric, kGBellTineBallad),
    P("Funk Tine", "Electric Pianos", "Tight, barking and dry, for comping.", "tine,funk,bark,dry", kElectric, kGFunkTine),
    P("Phased Tine Ballad", "Electric Pianos", "Very slow phaser, as on seventies ballads.", "tine,phaser,70s,ballad", kElectric, kGPhasedTineBallad),
    P("Thick Chorus Tine", "Electric Pianos", "Deep chorus: wide and watery.", "tine,chorus,wide,80s", kElectric, kGThickChorusTine),
    P("Compressed Tine", "Electric Pianos", "Even and close, for sitting under a vocal.", "tine,compressed,session", kElectric, kGCompressedTine),
    P("Reed Warm", "Electric Pianos", "A reed piano with its edges rounded off.", "reed,warm,soft", kElectric, kGReedWarm),
    P("Reed Bark", "Electric Pianos", "Dug in hard: the honk of a reed under pressure.", "reed,bark,rock,drive", kElectric, kGReedBark),
    P("Reed Echo", "Electric Pianos", "Reed piano with slap echo, like early rock.", "reed,echo,vintage,rock", kElectric, kGReedEcho),
    P("Reed Spring", "Electric Pianos", "Reed through a small combo with a spring tank.", "reed,spring,vintage", kElectric, kGReedSpring),
    P("Reed Chorus", "Electric Pianos", "A wide, shimmering reed for pop ballads.", "reed,chorus,pop", kElectric, kGReedChorus),
    P("Reed Lo-Fi", "Electric Pianos", "Dusty, dull and wobbling.", "reed,lofi,hiphop,dark", kElectric, kGReedLoFi),
    P("Reed Phase Funk", "Electric Pianos", "Fast phaser on a barking reed.", "reed,phaser,funk", kElectric, kGReedPhaseFunk),
    P("Toy Tine", "Electric Pianos", "Short, thin tines like a music box in a tin.", "tine,toy,bell,lofi", kElectric, kGToyTine),
    P("Stage Tine Rotary", "Electric Pianos", "Tines through a rotary cabinet, spinning slowly.", "tine,rotary,gospel,leslie", kElectric, kGStageTineRotary),
    P("Fast Rotary Reed", "Electric Pianos", "A reed through a fast rotary, full of motion.", "reed,rotary,gospel", kElectric, kGFastRotaryReed),
    P("Night Club Tine", "Electric Pianos", "Round tines with a touch of everything.", "tine,jazz,club,warm", kElectric, kGNightClubTine),
    P("Long Decay Tine", "Electric Pianos", "Tines that keep ringing, for slow music.", "tine,sustain,ambient", kElectric, kGLongDecayTine),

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
    P("Jimmy's Combo", "Tonewheel Organs", "Full lower drawbars with third percussion.", "organ,jazz,trio,percussion", kOrgan, kGJimmysCombo),
    P("Big Eight Foot", "Tonewheel Organs", "The 16, 5 1/3 and 8 together: round and huge.", "organ,big,warm,gospel", kOrgan, kGBigEightFoot),
    P("All Stops Out", "Tonewheel Organs", "Every drawbar out, spinning fast.", "organ,full,rock,gospel", kOrgan, kGAllStopsOut),
    P("Shuffle Drawbars", "Tonewheel Organs", "Warm, gritty and swung.", "organ,blues,drive", kOrgan, kGShuffleDrawbars),
    P("Clean Second Perc", "Tonewheel Organs", "Soft second-harmonic percussion over two drawbars.", "organ,soft,percussion,jazz", kOrgan, kGCleanSecondPerc),
    P("Gospel Shout", "Tonewheel Organs", "Everything for the last chorus.", "organ,gospel,shout,drive", kOrgan, kGGospelShout),
    P("Sunday Morning", "Tonewheel Organs", "Gentle flutes with a soft swirl.", "organ,gospel,soft,church", kOrgan, kGSundayMorning),
    P("Rock Screamer", "Tonewheel Organs", "Top drawbars, pushed hard into the amp.", "organ,rock,drive,aggressive", kOrgan, kGRockScreamer),
    P("Purple Organ", "Tonewheel Organs", "Dark, heavy and overdriven, for riffs.", "organ,rock,heavy,riff", kOrgan, kGPurpleOrgan),
    P("Whiter Shade", "Tonewheel Organs", "Sustained upper flutes, with a slow rotary.", "organ,ballad,classic,slow", kOrgan, kGWhiterShade),
    P("Ska Bubble", "Tonewheel Organs", "Short, clipped and dry.", "organ,ska,reggae,percussion", kOrgan, kGSkaBubble),
    P("Skating Rink", "Tonewheel Organs", "Bright and bouncy, with fast vibrato.", "organ,theatre,vibrato,bright", kOrgan, kGSkatingRink),
    P("Cinema Lobby", "Tonewheel Organs", "A sweet, wide tremulant.", "organ,theatre,sweet", kOrgan, kGCinemaLobby),
    P("Pedal Point", "Tonewheel Organs", "Low and sustained: a floor under everything.", "organ,bass,pedal,dark", kOrgan, kGPedalPoint),
    P("Soft Pad Drawbars", "Tonewheel Organs", "Slow rotary and no click: nearly a string pad.", "organ,pad,soft,ambient", kOrgan, kGSoftPadDrawbars),
    P("Hollow Fifth", "Tonewheel Organs", "The bare quint: strange and medieval.", "organ,hollow,dark", kOrgan, kGHollowFifth),
    P("Upper Whistle", "Tonewheel Organs", "Only the top drawbars: a clear, high whistle.", "organ,bright,high", kOrgan, kGUpperWhistle),
    P("Soul Stack", "Tonewheel Organs", "Fat and warm under a horn section.", "organ,soul,warm,band", kOrgan, kGSoulStack),
    P("Dirty Blues Perc", "Tonewheel Organs", "Percussion and grit, slow rotary.", "organ,blues,percussion,drive", kOrgan, kGDirtyBluesPerc),
    P("Leaky Wheels", "Tonewheel Organs", "An old console with a lot of leakage and click.", "organ,vintage,lofi", kOrgan, kGLeakyWheels),
    P("Tape Organ", "Tonewheel Organs", "Warm and saturated, as on a soul record.", "organ,tape,soul,vintage", kOrgan, kGTapeOrgan),
    P("Spring Organ", "Tonewheel Organs", "Surf and early rock: an organ in a spring tank.", "organ,spring,surf,vintage", kOrgan, kGSpringOrgan),
    P("Quiet Ballad Bars", "Tonewheel Organs", "Soft drawbars for under a singer.", "organ,ballad,soft", kOrgan, kGQuietBalladBars),
    P("Reggae Chop", "Tonewheel Organs", "Short bright stabs on the offbeat.", "organ,reggae,stab,percussion", kOrgan, kGReggaeChop),
    P("Mic Back Rotary", "Tonewheel Organs", "The cabinet heard from across the room.", "organ,rotary,room,leslie", kOrgan, kGMicBackRotary),

    P("Combo Organ", "Combo & Pipe Organs", "Bright transistor buzz with vibrato: 60s garage and surf.", "organ,combo,transistor,farfisa,vox,60s", kOrgan, kComboBright),
    P("Soft Combo", "Combo & Pipe Organs", "Mellow reedy transistor organ.", "organ,combo,transistor,farfisa,vox,soft", kOrgan, kComboSoft),
    P("Garage Combo", "Combo & Pipe Organs", "Driven and rude.", "organ,combo,transistor,vox,drive,rock", kOrgan, kComboGarage),
    P("Church Principal", "Combo & Pipe Organs", "8' and 4' principals in a stone nave.", "organ,pipe,church,classical,bach", kOrgan, kPipePrincipal),
    P("Full Pipe", "Combo & Pipe Organs", "Full registration in a long reverberant space.", "organ,pipe,church,classical,full", kOrgan, kPipeFull),
    P("Pipe Flute", "Combo & Pipe Organs", "A single soft flute stop, with a breathy chiff.", "organ,pipe,flute,soft,classical", kOrgan, kPipeFlute),
    P("Surf Combo", "Combo & Pipe Organs", "Reedy and bright, in a spring tank.", "organ,combo,surf,spring", kOrgan, kGSurfCombo),
    P("Sixties Beat Combo", "Combo & Pipe Organs", "Thin, sharp and full of vibrato.", "organ,combo,60s,british", kOrgan, kGSixtiesBeatCombo),
    P("Dark Combo", "Combo & Pipe Organs", "Filtered and woody: an unusual, soft reed.", "organ,combo,dark", kOrgan, kGDarkCombo),
    P("Psych Combo", "Combo & Pipe Organs", "Through a phaser and into a long echo.", "organ,combo,psychedelic,phaser", kOrgan, kGPsychCombo),
    P("Garage Fuzz Combo", "Combo & Pipe Organs", "Overdriven and rude, for three chords.", "organ,combo,fuzz,rock", kOrgan, kGGarageFuzzCombo),
    P("Baroque Flutes", "Combo & Pipe Organs", "8' and 4' flutes in a modest room.", "organ,pipe,bach,flute", kOrgan, kGBaroqueFlutes),
    P("Plenum", "Combo & Pipe Organs", "Principals and mixtures: the full chorus of a pipe organ.", "organ,pipe,bach,full", kOrgan, kGPlenum),
    P("Cathedral Reeds", "Combo & Pipe Organs", "Trumpet stops ringing down a stone nave.", "organ,pipe,reed,big", kOrgan, kGCathedralReeds),
    P("Quiet Gedackt", "Combo & Pipe Organs", "A single stopped flute, close and soft.", "organ,pipe,soft,flute", kOrgan, kGQuietGedackt),
    P("Village Church", "Combo & Pipe Organs", "A small instrument in a small church.", "organ,pipe,church,small", kOrgan, kGVillageChurch),
    P("Trembling Voices", "Combo & Pipe Organs", "Celeste stops with a slow tremulant.", "organ,pipe,celeste,soft", kOrgan, kGTremblingVoices),
    P("Pedal Sixteen", "Combo & Pipe Organs", "The deep stops alone: felt more than heard.", "organ,pipe,bass,big", kOrgan, kGPedalSixteen),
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
    P("Morning Haze", "Poly Synths", "A soft two-pulse pad that wakes up slowly.", "synth,pad,soft,pwm", kSynth, kGMorningHaze),
    P("Warm Blanket", "Poly Synths", "Dark, wide and simple, under everything.", "synth,pad,warm,dark", kSynth, kGWarmBlanket),
    P("Open Sky", "Poly Synths", "Bright and airy, with noise in the top.", "synth,pad,air,bright", kSynth, kGOpenSky),
    P("Deep Current", "Poly Synths", "Slowly moving, with the LFO on the filter.", "synth,pad,dark,evolving", kSynth, kGDeepCurrent),
    P("Eighties Strings", "Poly Synths", "The bright solina-style ensemble of pop ballads.", "synth,strings,80s,ensemble", kSynth, kGEightiesStrings),
    P("Cello Section", "Poly Synths", "Low strings with a slow bow.", "synth,strings,dark,orchestral", kSynth, kGCelloSection),
    P("High Violins", "Poly Synths", "Thin and sweet, with vibrato arriving late.", "synth,strings,bright,orchestral", kSynth, kGHighViolins),
    P("Hall Choir", "Poly Synths", "Oohs in a long room.", "synth,choir,vocal,pad", kSynth, kGHallChoir),
    P("Aah Voices", "Poly Synths", "An open vowel with a slow formant drift.", "synth,choir,vocal,evolving", kSynth, kGAahVoices),
    P("Dusty Tape Pad", "Poly Synths", "Warped, soft and old.", "synth,pad,lofi,tape,vintage", kSynth, kGDustyTapePad),
    P("Glass Pad", "Poly Synths", "Octave sines that bloom out of nothing.", "synth,pad,glass,bell", kSynth, kGGlassPad),
    P("Sync Pad", "Poly Synths", "A pad with a slowly tearing top.", "synth,pad,sync,evolving", kSynth, kGSyncPad),
    P("Filter Tide", "Poly Synths", "The filter rises and falls with each note.", "synth,pad,sweep,evolving", kSynth, kGFilterTide),
    P("Dark Matter", "Poly Synths", "A low, resonant drone.", "synth,pad,drone,dark,film", kSynth, kGDarkMatter),
    P("Silver Lining", "Poly Synths", "Bright band-passed saws, shimmering on top.", "synth,pad,bright,evolving", kSynth, kGSilverLining),
    P("Section Brass", "Poly Synths", "Warm brass with a soft swell.", "synth,brass,warm,section", kSynth, kGSectionBrass),
    P("Bright Horns", "Poly Synths", "Fast filter and hard attack, for hits.", "synth,brass,bright,stab", kSynth, kGBrightHorns),
    P("Soft French Horns", "Poly Synths", "Round and distant, with slow attack.", "synth,brass,soft,orchestral", kSynth, kGSoftFrenchHorns),
    P("Sax Pad Brass", "Poly Synths", "A reedy brass with nasal bite.", "synth,brass,reed,nasal", kSynth, kGSaxPadBrass),
    P("Poly Fanfare", "Poly Synths", "Unison stabs that fill a stadium.", "synth,brass,big,80s", kSynth, kGPolyFanfare),
    P("Soft Digital Keys", "Poly Synths", "Clean, simple and glassy, like an early digital piano.", "synth,keys,bell,80s", kSynth, kGSoftDigitalKeys),
    P("Tine Machine", "Poly Synths", "A synthesised electric piano with a bright bell.", "synth,keys,fm,80s", kSynth, kGTineMachine),
    P("Metal Plates", "Poly Synths", "Struck metal: clanging poly mod.", "synth,bell,metallic,polymod", kSynth, kGMetalPlates),
    P("Wood Blocks", "Poly Synths", "Short, knocking and hollow.", "synth,percussive,wood,short", kSynth, kGWoodBlocks),
    P("Pluck Harp Synth", "Poly Synths", "A plucked sawtooth with a fast filter.", "synth,pluck,keys", kSynth, kGPluckHarpSynth),
    P("Plucked Pulse", "Poly Synths", "Hollow plucks for fast parts.", "synth,pluck,pulse", kSynth, kGPluckedPulse),
    P("Stab House", "Poly Synths", "A filtered chord stab with a little drive.", "synth,stab,dance,short", kSynth, kGStabHouse),
    P("Toy Organ Synth", "Poly Synths", "A small square-wave keyboard from a toy shop.", "synth,toy,lofi,square", kSynth, kGToyOrganSynth),
    P("Accordion Reeds", "Poly Synths", "Two detuned narrow pulses.", "synth,reed,accordion,folk", kSynth, kGAccordionReeds),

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
    P("Bouncy Mono", "Bass & Leads", "Bright snap and a quick decay.", "synth,bass,mono,funk", kSynth, kGBouncyMono),
    P("Soft Sub", "Bass & Leads", "Nearly a sine: more felt than heard.", "synth,bass,sub,soft", kSynth, kGSoftSub),
    P("Square Bass", "Bass & Leads", "Hollow and woody.", "synth,bass,square,mono", kSynth, kGSquareBass),
    P("Saw Bass", "Bass & Leads", "A big, plain sawtooth for rock.", "synth,bass,saw,rock", kSynth, kGSawBass),
    P("Acid Line", "Bass & Leads", "High resonance and glide, played legato.", "synth,bass,acid,legato,dance", kSynth, kGAcidLine),
    P("Reso Square", "Bass & Leads", "A squelchy square with a slow filter.", "synth,bass,acid,square", kSynth, kGResoSquare),
    P("Finger Bass", "Bass & Leads", "Plucked, rounded and quick, like a played bass.", "synth,bass,pluck,round", kSynth, kGFingerBass),
    P("Slap Machine", "Bass & Leads", "A hard transient and a thin body.", "synth,bass,slap,funk", kSynth, kGSlapMachine),
    P("Eighties Sequence Bass", "Bass & Leads", "Tight and even, for eighth-note lines.", "synth,bass,80s,tight", kSynth, kGEightiesSequenceBass),
    P("Pulse Drone Bass", "Bass & Leads", "Thick moving pulse, for long notes.", "synth,bass,pulse,evolving", kSynth, kGPulseDroneBass),
    P("Sync Growl Bass", "Bass & Leads", "Tearing sync under a heavy filter.", "synth,bass,sync,aggressive", kSynth, kGSyncGrowlBass),
    P("Velocity Bass", "Bass & Leads", "Soft is round; dig in and it barks.", "synth,bass,velocity,dynamic", kSynth, kGVelocityBass),
    P("Upright Bass Synth", "Bass & Leads", "Woody thump with a short bloom.", "synth,bass,jazz,acoustic", kSynth, kGUprightBassSynth),
    P("Tape Bass", "Bass & Leads", "Saturated and dull, like an old record.", "synth,bass,tape,vintage", kSynth, kGTapeBass),
    P("Wobble Bass", "Bass & Leads", "The filter moves in time.", "synth,bass,lfo,dance", kSynth, kGWobbleBass),
    P("Round Solo", "Bass & Leads", "Warm, simple and singing.", "synth,lead,warm,solo", kSynth, kGRoundSolo),
    P("Brass Lead", "Bass & Leads", "A loud horn-like line.", "synth,lead,brass,solo", kSynth, kGBrassLead),
    P("Saw Solo", "Bass & Leads", "Three saws and a touch of echo.", "synth,lead,saw,bright,solo", kSynth, kGSawSolo),
    P("Thin Lead", "Bass & Leads", "A narrow pulse that cuts through a band.", "synth,lead,pulse,nasal,solo", kSynth, kGThinLead),
    P("Flute Lead", "Bass & Leads", "Breathy, with a soft attack.", "synth,lead,flute,soft,solo", kSynth, kGFluteLead),
    P("Violin Lead", "Bass & Leads", "A bowed line with a late vibrato.", "synth,lead,violin,solo", kSynth, kGViolinLead),
    P("Portamento Square", "Bass & Leads", "Slides between notes like an old game.", "synth,lead,square,glide,solo", kSynth, kGPortamentoSquare),
    P("Screaming Sync", "Bass & Leads", "Wide open, with the sync swept by hand of the envelope.", "synth,lead,sync,aggressive,solo", kSynth, kGScreamingSync),
    P("Poly Mod Howl", "Bass & Leads", "Osc 2 pulls Osc 1's pitch into a nasal howl.", "synth,lead,polymod,aggressive,solo", kSynth, kGPolyModHowl),
    P("Gritty Lead", "Bass & Leads", "Driven into the filter and held there.", "synth,lead,drive,rock,solo", kSynth, kGGrittyLead),
    P("Bent Note Lead", "Bass & Leads", "Every note scoops up from below.", "synth,lead,glide,blues,solo", kSynth, kGBentNoteLead),
    P("Soft Sine Lead", "Bass & Leads", "Very plain, very clean.", "synth,lead,sine,soft,solo", kSynth, kGSoftSineLead),

    P("Running Eighths", "Arps & Motion", "A driving sixteenth pattern over two octaves, in time.", "arp,synth,sequence,rhythm,80s", kSynth, kArpRunning),
    P("Crystal Arp", "Arps & Motion", "Glassy triplets climbing and falling through three octaves.", "arp,synth,bell,glass,ambient", kSynth, kArpCrystal),
    P("Random Sparks", "Arps & Motion", "Notes of your chord in no order, thrown across the room.", "arp,synth,random,texture", kSynth, kArpRandom),
    P("Held Pulse", "Arps & Motion", "Keeps playing after you let go, until the next chord.", "arp,synth,hold,pad,pwm", kSynth, kArpHeld),
    P("Piano Arpeggios", "Arps & Motion", "A concert grand that plays your chords in rolling eighths.", "arp,piano,rolling,ballad", kAcoustic, kArpPiano),
    P("Strummed Keys", "Arps & Motion", "Each chord is strummed, as across guitar strings.", "strum,synth,guitar,pluck,keys", kSynth, kStrumKeys),
    P("Strummed Harp", "Arps & Motion", "Plucked strings with each chord swept by hand.", "strum,harp,plucked,ambient", kAcoustic, kStrumHarp),
    P("Follow Bass", "Arps & Motion", "Hold a chord and this plays its root, down in the bass.", "follow,bass,synth,band", kSynth, kFollowRoot),
    P("Walking Follow", "Arps & Motion", "Root, fifth and octave of your chord, in quarter notes.", "follow,arp,bass,band,walking", kSynth, kFollowWalk),
    P("Slow Eighths", "Arps & Motion", "Warm eighth-notes under a song.", "arp,synth,slow,warm", kSynth, kGSlowEighths),
    P("Rising Sixteenths", "Arps & Motion", "Up four octaves and back to the start.", "arp,synth,fast,rising", kSynth, kGRisingSixteenths),
    P("Falling Triplets", "Arps & Motion", "Tumbles down through your chord.", "arp,synth,triplet,falling", kSynth, kGFallingTriplets),
    P("Pattern Bass", "Arps & Motion", "A bass line from whatever you hold.", "arp,bass,pattern,sequence", kSynth, kGPatternBass),
    P("Ping Pong Arp", "Arps & Motion", "Each note lands somewhere else in the room.", "arp,synth,stereo,echo", kSynth, kGPingPongArp),
    P("Arp Bells", "Arps & Motion", "Bell tones, in time.", "arp,bell,glass,ambient", kModal, kGArpBells),
    P("Arp Marimba", "Arps & Motion", "A marimba part from a held chord.", "arp,mallet,marimba,minimal", kModal, kGArpMarimba),
    P("Arp Clavinet", "Arps & Motion", "Funk clav in sixteenths.", "arp,clavinet,funk", kModal, kGArpClavinet),
    P("Arp Tines", "Arps & Motion", "Electric piano rolling through a chord.", "arp,electric,tine,ballad", kElectric, kGArpTines),
    P("Arp Harp", "Arps & Motion", "A harpist's glissando, in time.", "arp,harp,plucked", kModal, kGArpHarp),
    P("Held Sparkle", "Arps & Motion", "Set it going, and play over the top.", "arp,hold,synth,bell", kSynth, kGHeldSparkle),
    P("Held Bass Pattern", "Arps & Motion", "Holds the bass line while both hands play.", "arp,hold,bass,band", kSynth, kGHeldBassPattern),
    P("Strummed Nylon", "Arps & Motion", "Soft plucks, swept across the strings.", "strum,guitar,nylon,plucked", kModal, kGStrummedNylon),
    P("Strummed Steel", "Arps & Motion", "Bright strings, hit hard.", "strum,guitar,steel,bright", kModal, kGStrummedSteel),
    P("Slow Strum Pad", "Arps & Motion", "Each chord unfolds from the bottom up.", "strum,pad,synth,slow", kSynth, kGSlowStrumPad),

    P("Vibraphone", "Mallets & Plucked", "Warm metal bars with the motor off.", "mallet,vibes,jazz,warm", kModal, kMoVibraphone),
    P("Vibes with Motor", "Mallets & Plucked", "Turning discs: the slow shimmer of a ballad.", "mallet,vibes,jazz,tremolo", kModal, kMoVibeswithMotor),
    P("Hard Vibes", "Mallets & Plucked", "Bright cord mallets, for lines that cut.", "mallet,vibes,bright", kModal, kMoHardVibes),
    P("Concert Marimba", "Mallets & Plucked", "Rosewood bars on long tubes.", "mallet,marimba,warm,wood", kModal, kMoConcertMarimba),
    P("Soft Marimba", "Mallets & Plucked", "Yarn mallets, close and round.", "mallet,marimba,soft,ambient", kModal, kMoSoftMarimba),
    P("Xylophone", "Mallets & Plucked", "Hard, dry and quick.", "mallet,xylophone,bright,short", kModal, kMoXylophone),
    P("Glockenspiel", "Mallets & Plucked", "Steel bars, clear as bells.", "mallet,glockenspiel,bell,bright", kModal, kMoGlockenspiel),
    P("Celesta", "Mallets & Plucked", "Felt on steel: a music box in a hall.", "mallet,celesta,bell,soft,classical", kModal, kMoCelesta),
    P("Kalimba", "Mallets & Plucked", "Plucked metal tines over a wooden box.", "plucked,kalimba,africa,soft", kModal, kMoKalimba),
    P("Tubular Bells", "Mallets & Plucked", "Long tubes, struck: slow to fade.", "bell,tubular,orchestra,big", kModal, kMoTubularBells),
    P("Concert Harp", "Mallets & Plucked", "Plucked in the middle of the string, ringing freely.", "plucked,harp,orchestra,ambient", kModal, kMoConcertHarp),
    P("Bright Harp", "Mallets & Plucked", "Plucked near the frame, thin and clear.", "plucked,harp,bright", kModal, kMoBrightHarp),
    P("Clavinet", "Mallets & Plucked", "A tangent on a short string: funk in a box.", "plucked,clavinet,funk,keys", kModal, kMoClavinet),
    P("Clavinet Phase", "Mallets & Plucked", "The funk clavinet, through a phaser.", "plucked,clavinet,funk,phaser", kModal, kMoClavinetPhase),
    P("Hammered Dulcimer", "Mallets & Plucked", "Paired strings, struck with light hammers.", "plucked,dulcimer,folk,struck", kModal, kMoHammeredDulcimer),
    P("Cimbalom", "Mallets & Plucked", "Heavy strings and a damper: dark and wild.", "plucked,cimbalom,folk,struck", kModal, kMoCimbalom),
    P("Bowed Vibes", "Mallets & Plucked", "As if drawn with a bow: slow and pure.", "mallet,vibes,soft,ambient", kModal, kGBowedVibes),
    P("Fast Motor Vibes", "Mallets & Plucked", "The motor up high: nervous and bright.", "mallet,vibes,tremolo", kModal, kGFastMotorVibes),
    P("Felt Vibes", "Mallets & Plucked", "Soft yarn on metal, in a small club.", "mallet,vibes,soft,jazz", kModal, kGFeltVibes),
    P("Vibes in a Hall", "Mallets & Plucked", "Long tail and a distant motor.", "mallet,vibes,hall,ambient", kModal, kGVibesinaHall),
    P("Bass Marimba", "Mallets & Plucked", "Big bars and long tubes.", "mallet,marimba,bass,wood", kModal, kGBassMarimba),
    P("Hard Marimba", "Mallets & Plucked", "Rubber mallets for fast passages.", "mallet,marimba,bright", kModal, kGHardMarimba),
    P("Balafon", "Mallets & Plucked", "Wood bars over gourds, with a buzz of contact.", "mallet,balafon,africa,wood", kModal, kGBalafon),
    P("Soft Xylophone", "Mallets & Plucked", "Wooden and short, with a rounder mallet.", "mallet,xylophone,soft", kModal, kGSoftXylophone),
    P("Music Box", "Mallets & Plucked", "Tiny steel teeth in a wooden case.", "bell,music box,toy,sweet", kModal, kGMusicBox),
    P("Crystal Bells", "Mallets & Plucked", "Glockenspiel in a large, cold room.", "bell,glass,ambient,bright", kModal, kGCrystalBells),
    P("Toy Piano", "Mallets & Plucked", "Steel rods struck by little hammers.", "toy,bell,lofi", kModal, kGToyPiano),
    P("Warm Celesta", "Mallets & Plucked", "Softer hammers, close to the case.", "celesta,soft,bell", kModal, kGWarmCelesta),
    P("Thumb Piano", "Mallets & Plucked", "Short and woody, with a click.", "plucked,kalimba,wood,short", kModal, kGThumbPiano),
    P("Kalimba in Rain", "Mallets & Plucked", "Soft tines in a wet, open space.", "plucked,kalimba,ambient", kModal, kGKalimbainRain),
    P("Church Bells", "Mallets & Plucked", "Heavy, slow and a long way off.", "bell,tubular,church,big", kModal, kGChurchBells),
    P("Soft Chimes", "Mallets & Plucked", "Tubular bells with leather mallets.", "bell,tubular,soft", kModal, kGSoftChimes),
    P("Clavinet Wah", "Mallets & Plucked", "Clav through a moving phaser, bright and funky.", "clavinet,funk,phaser,bright", kModal, kGClavinetWah),
    P("Muted Clavinet", "Mallets & Plucked", "Short and dark: nearly percussion.", "clavinet,muted,funk,short", kModal, kGMutedClavinet),
    P("Spring Harp", "Mallets & Plucked", "An odd, wet surf-guitar harp.", "plucked,harp,spring,surf", kModal, kGSpringHarp),
    P("Zither", "Mallets & Plucked", "Thin wire strings, close to the bridge.", "plucked,zither,folk,bright", kModal, kGZither),
    P("Santur", "Mallets & Plucked", "Light hammers on paired wires.", "plucked,santur,persian,struck", kModal, kGSantur),
    P("Damped Cimbalom", "Mallets & Plucked", "Short, dark blows with the damper on.", "plucked,cimbalom,folk,short", kModal, kGDampedCimbalom),

    P("Spanish Cedar", "Guitars", "A warm cedar-top classical guitar, played with the fingers.", "guitar,nylon,classical,warm,spanish", kGuitar, kNylonCedar),
    P("Spanish Spruce", "Guitars", "A clear spruce-top classical guitar that carries.", "guitar,nylon,classical,bright,spanish", kGuitar, kNylonSpruce),
    P("Dolce Nylon", "Guitars", "Played over the sound hole with soft flesh: sweet and round.", "guitar,nylon,soft,warm", kGuitar, kNylonDolce),
    P("Ponticello Nylon", "Guitars", "Right by the bridge with the nail: thin and metallic.", "guitar,nylon,bright,thin", kGuitar, kNylonPonticello),
    P("Flamenco Nail", "Guitars", "Hard nails, short notes and plenty of attack.", "guitar,nylon,flamenco,bright,short", kGuitar, kNylonFlamenco),
    P("Concert Hall Guitar", "Guitars", "A recital guitar in a long, clear room.", "guitar,nylon,hall,classical", kGuitar, kNylonHall),
    P("Bossa Nylon", "Guitars", "Thumb and soft fingers, for quiet bossa.", "guitar,nylon,bossa,jazz,soft", kGuitar, kNylonBossa),
    P("Close Mic Nylon", "Guitars", "Right up against the strings, every finger audible.", "guitar,nylon,close,intimate", kGuitar, kNylonClose),
    P("Picked Nylon", "Guitars", "Hold a chord and the fingers pick through it.", "guitar,nylon,arp,picked", kGuitar, kNylonPicked),
    P("Stage Piezo Nylon", "Guitars", "A nylon guitar through its bridge pickup, as on a pop stage.", "guitar,nylon,piezo,stage,pop", kGuitar, kNylonPiezo),
    P("Strummed Spanish", "Guitars", "Each chord is brushed across the strings.", "guitar,nylon,strum", kGuitar, kNylonStrummed),
    P("Dreadnought", "Guitars", "A big steel-string with deep bass and woody mids.", "guitar,steel,acoustic,folk,big", kGuitar, kDreadnought),
    P("Strummed Dreadnought", "Guitars", "Each chord is brushed across steel strings.", "guitar,steel,acoustic,strum", kGuitar, kDreadnoughtStrum),
    P("Grand Auditorium", "Guitars", "A clear, even steel-string that sits well in a band.", "guitar,steel,acoustic,clear", kGuitar, kAuditorium),
    P("Fingerstyle Steel", "Guitars", "Fingertips on bronze strings, close and quiet.", "guitar,steel,acoustic,fingerstyle", kGuitar, kAuditoriumFingers),
    P("Archtop Comp", "Guitars", "A hollow jazz guitar with a pickup at the neck.", "guitar,archtop,jazz,electric,comp", kGuitar, kArchtopComp),
    P("Warm Archtop", "Guitars", "Round and dark, with the tone rolled back.", "guitar,archtop,jazz,electric,warm", kGuitar, kArchtopWarm),
    P("Clean Single Coil", "Guitars", "A solid body with a bright, glassy pickup.", "guitar,electric,clean,pop,bright", kGuitar, kSingleCoilClean),
    P("Funk Single Coil", "Guitars", "Bridge pickup and quick, muted fingers.", "guitar,electric,funk,clean,short", kGuitar, kSingleCoilFunk),
    P("Blues Humbucker", "Guitars", "Neck pickup into an amp just starting to break up.", "guitar,electric,blues,warm,drive", kGuitar, kHumbuckerBlues),
    P("Crunch Humbucker", "Guitars", "An amp pushed hard, for rock rhythm.", "guitar,electric,rock,drive,crunch", kGuitar, kHumbuckerCrunch),

    // ---- Basses ---------------------------------------------------------------------------------
    P("Upright Walking", "Basses", "A double bass under the fingers, made for a walking line.", "bass,double bass,upright,jazz,pizzicato,walking", kGuitar, kUprightWalking),
    P("Gut String Bass", "Basses", "Old gut strings: dark, short and full of wood.", "bass,double bass,upright,jazz,gut,dark", kGuitar, kUprightGut),
    P("Bebop Upright", "Basses", "Plucked near the bridge end, with a quick, clear attack.", "bass,double bass,upright,jazz,bright", kGuitar, kUprightBright),
    P("Ballad Upright", "Basses", "Long, round notes in a warm room.", "bass,double bass,upright,jazz,slow,warm", kGuitar, kUprightBallad),
    P("Fingered Electric", "Basses", "A solid-body bass played with the fingers, through a cabinet.", "bass,electric,finger,blues,rock", kGuitar, kElectricFinger),
    P("Flatwound Electric", "Basses", "Flat strings and the neck pickup: thuddy and old.", "bass,electric,flatwound,blues,soul,dark", kGuitar, kElectricFlat),
    P("Picked Electric", "Basses", "A pick near the bridge, for an edge that cuts.", "bass,electric,pick,rock,bright", kGuitar, kElectricPicked),
    P("Direct Electric", "Basses", "Straight into the desk, with no speaker in the way.", "bass,electric,direct,clean", kGuitar, kElectricDirect),

    // ---- Drums ----------------------------------------------------------------------------------
    P("Brush Kit", "Drums", "A small jazz kit played with wire brushes.", "drums,brushes,jazz,soft", kDrums, kKitBrushes),
    P("Club Brushes", "Drums", "Brushes in a warm room, with long cymbals.", "drums,brushes,jazz,ballad,warm", kDrums, kKitClubBrushes),
    P("Bebop Sticks", "Drums", "Small drums tuned high, and a ride that sings.", "drums,jazz,sticks,ride,swing", kDrums, kKitBebop),
    P("Studio Kit", "Drums", "Close and even: fits nearly anything.", "drums,studio,pop,rock", kDrums, kKitStudio),
    P("Rock Kit", "Drums", "Big drums, hit hard and left open.", "drums,rock,big,loud", kDrums, kKitRock),
    P("Big Room Kit", "Drums", "A large kit in a large space.", "drums,rock,big,room,ambient", kDrums, kKitBigRoom),
    P("Funk Kit", "Drums", "Tight, dry and punchy.", "drums,funk,soul,tight,dry", kDrums, kKitFunk),
    P("Vintage Kit", "Drums", "Loose heads and soft felt, from an old session.", "drums,vintage,soul,blues,warm", kDrums, kKitVintage),
    // ---- Reed Synths: subtractive patches after the registers of free-reed instruments. They are
    // synths in that spirit, not models of an accordion, so the category does not claim to be one.
    P("French Musette", "Reed Synths", "Three reeds tuned wide apart: the bal-musette of Paris.", "accordion,folk,musette,french,waltz", kSynth, kGFrenchMusette),
    P("Paris Cafe", "Reed Synths", "Musette with a little bellows shake, in a small room.", "accordion,folk,musette,french", kSynth, kGParisCafe),
    P("Italian Folk", "Reed Synths", "Bright, wet and cheerful: full register.", "accordion,folk,italian,bright", kSynth, kGItalianFolk),
    P("Irish Box", "Reed Synths", "Fast and reedy, tuned wet, for reels and jigs.", "accordion,folk,irish,celtic,reel", kSynth, kGIrishBox),
    P("Scottish Dance Band", "Reed Synths", "Three voices and a firm, clean attack.", "accordion,folk,scottish,celtic,dance", kSynth, kGScottishDanceBand),
    P("Conjunto", "Reed Synths", "The button box of Texas and northern Mexico.", "accordion,folk,tex-mex,conjunto,button", kSynth, kGConjunto),
    P("Cajun Squeezebox", "Reed Synths", "One row of loud, sharp diatonic reeds.", "accordion,folk,cajun,diatonic", kSynth, kGCajunSqueezebox),
    P("Balkan Bellows", "Reed Synths", "Hard and fast, for odd meters.", "accordion,folk,balkan,fast", kSynth, kGBalkanBellows),
    P("Klezmer Accordion", "Reed Synths", "Crying reeds that bend into the note.", "accordion,folk,klezmer,minor", kSynth, kGKlezmerAccordion),
    P("Polka Band", "Reed Synths", "Big, even and loud, with a low reed underneath.", "accordion,folk,polka,dance", kSynth, kGPolkaBand),
    P("Bayan", "Reed Synths", "The Russian button accordion: broad and dry.", "accordion,folk,russian,bayan,classical", kSynth, kGBayan),
    P("Tango Bandoneon", "Reed Synths", "Dark, dry and urgent: Buenos Aires.", "accordion,folk,tango,bandoneon,argentina", kSynth, kGTangoBandoneon),
    P("Tango Nuevo", "Reed Synths", "The bandoneon in a concert hall.", "accordion,folk,tango,bandoneon,concert", kSynth, kGTangoNuevo),
    P("Concertina", "Reed Synths", "Small, sweet and close: sea songs.", "accordion,folk,concertina,english", kSynth, kGConcertina),
    P("Village Harmonium", "Reed Synths", "A pumped reed organ in a wooden chapel.", "accordion,folk,harmonium,church,indian", kSynth, kGVillageHarmonium),
    P("Sea Shanty", "Reed Synths", "Rough and salty, played on deck.", "accordion,folk,shanty,rough", kSynth, kGSeaShanty),
    P("Jazz Cassotto", "Reed Synths", "Reeds in a tone chamber: dark, dry and warm.", "accordion,jazz,cassotto,warm,dry", kSynth, kGJazzCassotto),
    P("Bebop Accordion", "Reed Synths", "One clean reed, for fast lines.", "accordion,jazz,bebop,solo,dry", kSynth, kGBebopAccordion),
    P("Gypsy Swing", "Reed Synths", "Dry-tuned, quick and bright, beside a guitar.", "accordion,jazz,manouche,swing,french", kSynth, kGGypsySwing),
    P("Bossa Accordion", "Reed Synths", "Soft and low, with a breath of room.", "accordion,jazz,bossa,brazil,soft", kSynth, kGBossaAccordion),
    P("Forro Sanfona", "Reed Synths", "The bright accordion of north-east Brazil.", "accordion,folk,forro,brazil,dance", kSynth, kGForroSanfona),
    P("Ballad Reeds", "Reed Synths", "Slow bellows and a soft end to each note.", "accordion,jazz,ballad,soft", kSynth, kGBalladReeds),
    P("Big Band Reeds", "Reed Synths", "A section sound: 8' and 16' together.", "accordion,jazz,swing,section", kSynth, kGBigBandReeds),
    P("Chromatic Master", "Reed Synths", "All reeds in: the full concert register.", "accordion,jazz,concert,full", kSynth, kGChromaticMaster),
    P("Oboe Register", "Reed Synths", "8' and 4': thin and pointed.", "accordion,jazz,oboe,solo", kSynth, kGOboeRegister),
    P("Bassoon Register", "Reed Synths", "The low reed alone: woody and dark.", "accordion,jazz,bassoon,dark", kSynth, kGBassoonRegister),
    P("Modern Jazz Accordion", "Reed Synths", "Straight tuning and a touch of plate.", "accordion,jazz,modern,plate", kSynth, kGModernJazzAccordion),
    P("Blue Note Reeds", "Reed Synths", "Slow vibrato, late in the note.", "accordion,jazz,ballad,vibrato", kSynth, kGBlueNoteReeds),
    P("Stradella Bass", "Reed Synths", "Hold a chord: the left-hand buttons play its root.", "accordion,bass,follow,stradella", kSynth, kGStradellaBass),
    P("Oom-Pah Bass", "Reed Synths", "Root and fifth in turn, in time with the tempo.", "accordion,bass,follow,waltz,folk", kSynth, kGOomPahBass),
    T("Musette & Bass", "Reed Synths", "French musette on the right, buttons on the left.", "accordion,folk,split,musette,band", kSynth, "French Musette", kVMusetteBass, kLMusetteBass),
    T("Waltz for Two Hands", "Reed Synths", "Musette over an oom-pah left hand, in time.", "accordion,folk,split,waltz", kSynth, "Paris Cafe", kVWaltzforTwoHands, kLWaltzforTwoHands),
    T("Tango Duo", "Reed Synths", "Bandoneon with piano on the left.", "accordion,folk,tango,split,piano", kSynth, "Tango Bandoneon", kVTangoDuo, kLTangoDuo),
    T("Accordion & Nylon", "Reed Synths", "Folk box with a strummed guitar under it.", "accordion,folk,guitar,layer", kSynth, "Italian Folk", kVAccordionNylon, kLAccordionNylon),
    T("Jazz Accordion Trio", "Reed Synths", "Dark reeds over a walking bass.", "accordion,jazz,trio,walking,split", kSynth, "Jazz Cassotto", kVJazzAccordionTrio, kLJazzAccordionTrio),
    T("Accordion & Vibes", "Reed Synths", "The classic jazz doubling.", "accordion,jazz,vibes,layer", kSynth, "Modern Jazz Accordion", kNoChange, kLAccordionVibes),
    T("Gypsy Accordion & Guitar", "Reed Synths", "Quick reeds and a strummed rhythm.", "accordion,jazz,manouche,guitar,layer", kSynth, "Gypsy Swing", kVGypsyAccordionGuitar, kLGypsyAccordionGuitar),
    // ---- World: for the dream's ragas, maqamat, gamelan and koto (see kWTanpura for what each is).
    P("Tanpura Drone", "World", "A drone in the tanpura's place: home and its octave, slowly shimmering. A synth; the buzzing bridge is not modelled.", "world,drone,india,tanpura,raga", kSynth, kWTanpura),
    P("Shruti Box", "World", "Reeds held under a raga or a song: soft and even.", "world,drone,india,reed,harmonium", kSynth, kWShrutiBox),
    P("Bamboo Flute", "World", "Breathy and soft with a late vibrato, after the bansuri and the ney.", "world,flute,india,arabic,bansuri,ney,breath", kSynth, kWBambooFlute),
    P("Oud", "World", "Strings plucked hard by the bridge, short and woody: an oud's colour on the classical guitar model.", "world,plucked,arabic,oud", kGuitar, kWOud),
    P("Koto", "World", "Strings plucked close to the bridge, with a bright edge.", "world,plucked,japan,koto", kModal, kWKoto),
    P("Gamelan Saron", "World", "Bronze keys struck with a mallet, ringing long.", "world,gamelan,bronze,metallophone,java,bali", kModal, kWSaron),
    P("Gamelan Bonang", "World", "Small kettle gongs in a row: round and humming.", "world,gamelan,bronze,gong,java,bali", kModal, kWBonang),
    P("Gong Ageng", "World", "The great gong that closes a gamelan's cycle: low, soft and very long.", "world,gamelan,gong,bronze,low", kModal, kWGong),
    P("Singing Bowl", "World", "A metal bowl struck softly, beating slowly as it rings.", "world,bowl,bell,meditation,tibet", kModal, kWSingingBowl),
    P("Hand Drums", "World", "Open and muted strokes on hand drums, soft and dry.", "world,drums,hand,percussion", kDrums, kWHandDrums),
    P("Tabla Tones", "World", "Small drums tuned high and left to ring, in the tabla's place.", "world,drums,india,tabla,percussion", kDrums, kWTablaTones),
    P("Frame Drums", "World", "Deep, loose skins played with the fingers, after the riq and the def.", "world,drums,arabic,frame,percussion", kDrums, kWFrameDrums),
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
    P("Live Cloud", "Particles", "A cloud of what the other parts just played; bells when alone.", "particles,granular,live,freeze,ambient", kParticles, kPartLive),
    P("Rain on Glass", "Particles", "Fast glass droplets.", "particles,granular,glass,rain", kParticles, kGRainonGlass),
    P("Warm Dust", "Particles", "Soft sine grains floating about.", "particles,granular,sine,warm", kParticles, kGWarmDust),
    P("Bell Mist", "Particles", "Long bell grains overlapping into a chord.", "particles,granular,bell,pad", kParticles, kGBellMist),
    P("Reed Choir Cloud", "Particles", "Reedy grains that sound like distant voices.", "particles,granular,reed,choir", kParticles, kGReedChoirCloud),
    P("Sand", "Particles", "Very short, very dense breath.", "particles,granular,air,texture", kParticles, kGSand),
    P("Octave Shimmer", "Particles", "Half the grains jump an octave up.", "particles,granular,shimmer,bright", kParticles, kGOctaveShimmer),
    P("Slow Glass Rise", "Particles", "Blooms over four seconds.", "particles,granular,glass,swell", kParticles, kGSlowGlassRise),
    P("Solar Wind", "Particles", "Pitched air, with wide random tuning.", "particles,granular,air,evolving", kParticles, kGSolarWind),
    P("Tiny Chimes", "Particles", "Sparse, high and delicate.", "particles,granular,bell,sparse", kParticles, kGTinyChimes),
    P("Dust Storm", "Particles", "Everywhere at once.", "particles,granular,reed,dense", kParticles, kGDustStorm),
    P("Echo Motes", "Particles", "Few grains, many echoes in time.", "particles,granular,echo,sparse", kParticles, kGEchoMotes),
    P("Plate Cloud", "Particles", "Bell grains on a long plate.", "particles,granular,bell,plate", kParticles, kGPlateCloud),
    P("Long Live Cloud", "Particles", "Reads further back through the other parts; slow bells when alone.", "particles,granular,live,freeze,slow", kParticles, kGLongLiveCloud),
    P("Shattered Live", "Particles", "Short grains of the other parts, or of bells when alone.", "particles,granular,live,texture", kParticles, kGShatteredLive),
    P("Octave Live", "Particles", "The other parts climbing an octave, or bells when alone.", "particles,granular,live,shimmer", kParticles, kGOctaveLive),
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
    L("One-Player Trio", "Right hand plays the grand. Left-hand chords also play a bass.", "split,band,follow,bass,piano", kAcoustic, "Studio Grand", kNoChange, kHandsBass),
    L("Walking Trio", "Grand with a walking bass that follows your left hand, at the tempo.", "split,band,follow,walking,jazz", kAcoustic, "Jazz Club", kNoChange, kHandsWalk),
    L("Frozen Grand", "A grand whose last notes hang in the air as a cloud. Press ` to freeze them.", "layer,piano,particles,live,freeze,ambient", kAcoustic, "Concert Grand", kNoChange, kAddLive),
    L("Frozen Tines", "Electric piano turning into its own cloud.", "layer,electric,particles,live,freeze", kElectric, "Tine Stage", kNoChange, kAddLive),
    L("Frozen Choir", "A choir pad and a cloud of itself.", "layer,choir,particles,live,freeze", kSynth, "Choir Pad", kNoChange, kAddLive),
    L("Vibes & Grand", "Piano doubled by vibraphone, a jazz ballad sound.", "layer,piano,vibes,jazz", kAcoustic, "Jazz Club", kNoChange, kAddVibes),
    L("Harp & Strings", "Harp over slow pulse strings.", "layer,harp,strings,orchestra", kModal, "Concert Harp", kNoChange, kAddSilk),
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
    L("Felt & Snow", "Felt piano indoors, with a snowstorm at the window.", "layer,felt,snow,wind,ambience,sleep", kAcoustic, "Felt Piano", kSnow, std::span<const PresetLayer>{}),
    L("Temple Morning", "Soft piano and a far bell in a long, still room.", "layer,felt,bell,temple,ambience,meditation", kAcoustic, "Felt Piano", kTemple, std::span<const PresetLayer>{}),
    L("Porch Chimes", "Mellow tines with chimes and crickets on a warm night.", "layer,electric,chimes,night,ambience", kElectric, "Tine Mellow", kPorch, std::span<const PresetLayer>{}),
    L("Night Train", "Late jazz on a moving train.", "layer,electric,jazz,train,ambience", kElectric, "Tine Jazz", kNightTrain, std::span<const PresetLayer>{}),
    L("Harbour Waltz", "Musette on the quay, with boats and a bell buoy.", "layer,accordion,folk,harbour,ambience", kSynth, "French Musette", kHarbour, std::span<const PresetLayer>{}),
    L("Beach House", "An old upright with the windows open to the sea.", "layer,upright,ocean,beach,gulls,ambience", kAcoustic, "Parlour Upright", kBeach, std::span<const PresetLayer>{}),
    L("Jungle Pad", "A warm pad among birds and insects.", "layer,pad,jungle,birds,ambience", kSynth, "Warm Pad", kJungle, std::span<const PresetLayer>{}),
    L("Deep Sea", "A warm pad heard from under the water.", "layer,pad,underwater,dark,ambience", kSynth, "Warm Pad", kDeepSea, std::span<const PresetLayer>{}),
    L("Deep Space", "Slow bell grains in an endless, moving dark.", "layer,particles,space,dark,ambience,drone", kParticles, "Frozen Bells", kDeepSpace, std::span<const PresetLayer>{}),
    L("Radio Days", "An old upright through a radio that wakes as you play.", "layer,upright,radio,vintage,ambience", kAcoustic, "Old Upright", kRadioDays, std::span<const PresetLayer>{}),
    L("Waiting Room", "Felt piano, a quiet room and a slow clock.", "layer,felt,clock,room,ambience", kAcoustic, "Felt Piano", kWaitingRoom, std::span<const PresetLayer>{}),
    L("Frog Pond", "Mellow tines by the water at dusk.", "layer,electric,frogs,night,ambience", kElectric, "Tine Mellow", kFrogPond, std::span<const PresetLayer>{}),
    L("Before the Concert", "The audience settles as you start to play.", "layer,piano,concert,audience,ambience", kAcoustic, "Concert Grand", kBeforeConcert, std::span<const PresetLayer>{}),
    L("Long Flight", "A soft electric piano over a steady cabin.", "layer,electric,cabin,plane,ambience,sleep", kElectric, "Tine Mellow", kLongFlight, std::span<const PresetLayer>{}),
    L("City Rain", "Lo-fi tines over traffic in the rain.", "layer,electric,lofi,city,rain,ambience", kElectric, "Tine Lo-Fi", kCityRain, std::span<const PresetLayer>{}),
    L("Cave Bells", "Frozen bells over slow drips in the dark.", "layer,particles,bell,cave,ambience", kParticles, "Frozen Bells", kCave, std::span<const PresetLayer>{}),
    L("Mountain Stream", "Harp-like glass keys by running water.", "layer,glass,stream,forest,ambience", kSynth, "Glass Keys", kStream, std::span<const PresetLayer>{}),
    T("Grand & Velvet", "Layers & Splits", "Concert grand on a dark four-pole pad.", "layer,piano,pad,synth", kAcoustic, "Concert Grand", kNoChange, kLGrandVelvet),
    T("Grand & Cathedral Pad", "Layers & Splits", "A wide bed that opens the piano up.", "layer,piano,pad,big", kAcoustic, "Fifth Row", kNoChange, kLGrandCathedralPad),
    T("Grand & Hall Choir", "Layers & Splits", "Choir behind the piano, in the hall.", "layer,piano,choir,hall", kAcoustic, "Recital Hall", kNoChange, kLGrandHallChoir),
    T("Grand & Vibes", "Layers & Splits", "A touch of metal on the attack.", "layer,piano,vibes", kAcoustic, "Player's Bench", kNoChange, kLGrandVibes),
    T("Grand & Bells", "Layers & Splits", "Crystal over the top of each chord.", "layer,piano,bell", kAcoustic, "Concert Grand Bright", kNoChange, kLGrandBells),
    T("Felt & Glass Pad", "Layers & Splits", "Soft piano on a slow sine pad.", "layer,felt,pad,ambient", kAcoustic, "Felt Piano", kNoChange, kLFeltGlassPad),
    T("Tines & Silk", "Layers & Splits", "Electric piano on slow strings.", "layer,electric,strings", kElectric, "Warm Tine Ballad", kNoChange, kLTinesSilk),
    T("Reed & Brass", "Layers & Splits", "Reed piano with a section behind it.", "layer,electric,reed,brass", kElectric, "Reed Warm", kNoChange, kLReedBrass),
    T("Organ & Choir", "Layers & Splits", "Sunday morning, with voices.", "layer,organ,choir,gospel", kOrgan, "Sunday Morning", kNoChange, kLOrganChoir),
    T("Organ & Grand", "Layers & Splits", "The gospel pair, in a small church.", "layer,organ,piano,gospel", kOrgan, "Soul Stack", kNoChange, kLOrganGrand),
    T("Harp & Choir", "Layers & Splits", "Plucked strings and soft voices.", "layer,harp,choir,orchestra", kModal, "Concert Harp", kNoChange, kLHarpChoir),
    T("Marimba & Pad", "Layers & Splits", "Wood over a warm cloud.", "layer,marimba,pad,ambient", kModal, "Concert Marimba", kNoChange, kLMarimbaPad),
    T("Bass & Grand", "Layers & Splits", "Round synth bass under the left hand, grand on the right.", "split,bass,piano", kAcoustic, "Studio Grand", kNoChange, kLBassGrand),
    T("Finger Bass & Tines", "Layers & Splits", "Finger bass and electric piano.", "split,bass,electric", kElectric, "Warm Tine Ballad", kNoChange, kLFingerBassTines),
    T("Bass & Organ", "Layers & Splits", "Soft sub on the left, drawbars on the right.", "split,bass,organ", kOrgan, "Soul Stack", kNoChange, kLBassOrgan),
    T("Pad Left, Lead Right", "Layers & Splits", "Hold chords with one hand, solo with the other.", "split,pad,lead,synth", kSynth, "Round Solo", kNoChange, kLPadLeftLeadRight),
    T("Strings Left, Piano Right", "Layers & Splits", "An arranger's split.", "split,strings,piano", kAcoustic, "Concert Grand", kNoChange, kLStringsLeftPianoRight),
    T("Arp Left, Grand Right", "Layers & Splits", "A pattern on the left, free on the right.", "split,arp,piano", kAcoustic, "Studio Grand", kNoChange, kLArpLeftGrandRight),
    T("Wide Unison Keys", "Layers & Splits", "Tines and poly keys side by side.", "layer,electric,synth", kElectric, "Tine Stage", kNoChange, kLWideUnisonKeys),
    T("Frozen Harp", "Layers & Splits", "Harp turning into its own cloud.", "layer,harp,particles,live,freeze", kModal, "Concert Harp", kNoChange, kLFrozenHarp),
    T("Frozen Felt", "Layers & Splits", "Felt notes that hang and break up.", "layer,felt,particles,live,freeze", kAcoustic, "Felt Piano", kNoChange, kLFrozenFelt),
    T("Frozen Organ", "Layers & Splits", "An organ chord left hanging in the air.", "layer,organ,particles,live,freeze", kOrgan, "Soft Pad Drawbars", kNoChange, kLFrozenOrgan),
    T("Mallet Trio", "Layers & Splits", "Vibes, marimba and a soft bass.", "layer,mallet,split,bass", kModal, "Vibraphone", kNoChange, kLMalletTrio),

    T("Ballad: Grand & Strings", "Style Sets", "Grand with strings arriving behind it.", "ballad,style,piano,strings", kAcoustic, "Plate Grand", kNoChange, kLBalladGrandStrings),
    T("Ballad: Warm Tines", "Style Sets", "Electric piano, soft pad and a round bass.", "ballad,style,electric,pad", kElectric, "Warm Tine Ballad", kNoChange, kLBalladWarmTines),
    T("Ballad: Felt & Choir", "Style Sets", "Quiet and close, with voices far back.", "ballad,style,felt,choir", kAcoustic, "Felt Piano", kNoChange, kLBalladFeltChoir),
    T("Ballad: Singer's Grand", "Style Sets", "Soft on the left, clear on the right.", "ballad,style,piano", kAcoustic, "Late Night Grand", kNoChange, kLBalladSingersGrand),
    T("Ballad: Organ Bed", "Style Sets", "Piano over a quiet organ.", "ballad,style,piano,organ", kAcoustic, "Concert Grand", kNoChange, kLBalladOrganBed),
    T("Ballad: Big Finish", "Style Sets", "For the last chorus: everything open.", "ballad,style,big,piano", kAcoustic, "Nine Foot Thunder", kNoChange, kLBalladBigFinish),
    T("Gospel: Church Band", "Style Sets", "Bright grand and a spinning organ.", "gospel,style,piano,organ", kAcoustic, "Bright Pop", kNoChange, kLGospelChurchBand),
    T("Gospel: Praise Organ", "Style Sets", "Organ with a bass under the left hand.", "gospel,style,organ,bass", kOrgan, "Gospel Shout", kVGospelPraiseOrgan, kLGospelPraiseOrgan),
    T("Gospel: Quiet Prayer", "Style Sets", "Soft drawbars and warm tines.", "gospel,style,organ,electric,soft", kOrgan, "Sunday Morning", kVGospelQuietPrayer, kLGospelQuietPrayer),
    T("Gospel: Choir Stand", "Style Sets", "Organ, piano and choir all at once.", "gospel,style,organ,choir,piano", kOrgan, "Whiter Shade", kNoChange, kLGospelChoirStand),
    T("Gospel: Shout Band", "Style Sets", "Fast rotary, hard piano, walking bass.", "gospel,style,organ,shout", kOrgan, "All Stops Out", kVGospelShoutBand, kLGospelShoutBand),
    T("Gospel: Tines & Rotary", "Style Sets", "Electric piano through a spinning cabinet.", "gospel,style,electric,rotary", kElectric, "Stage Tine Rotary", kNoChange, kLGospelTinesRotary),
    T("80s: Power Ballad", "Style Sets", "Glassy keys and a huge pad.", "80s,style,pop,pad,keys", kSynth, "Soft Digital Keys", kV80sPowerBallad, kL80sPowerBallad),
    T("80s: Stadium Rock", "Style Sets", "Brass stabs over a driving eighth-note bass.", "80s,style,rock,brass,bass", kSynth, "Stadium Brass", kNoChange, kL80sStadiumRock),
    T("80s: Bright Poly", "Style Sets", "Plucky keys with an arpeggio on the left.", "80s,style,pop,arp", kSynth, "Poly Keys", kNoChange, kL80sBrightPoly),
    T("80s: Dance Floor", "Style Sets", "Bass, pad and a sparkling top.", "80s,style,dance,synth", kSynth, "Stab House", kV80sDanceFloor, kL80sDanceFloor),
    T("80s: Electric Love", "Style Sets", "Bell tines and a thick chorus.", "80s,style,electric,ballad", kElectric, "Bell Tine Ballad", kNoChange, kL80sElectricLove),
    T("80s: Synth Solo", "Style Sets", "A singing lead over a held pad.", "80s,style,lead,pad", kSynth, "Singing Lead", kNoChange, kL80sSynthSolo),
    T("80s: Night Drive", "Style Sets", "Sequence bass, wide strings and a slow glide.", "80s,style,synthwave,bass", kSynth, "Wide Glide", kNoChange, kL80sNightDrive),
    T("Film: Vast Piano", "Style Sets", "A single piano and a very big room.", "film,style,piano,ambient", kAcoustic, "Back of the Hall", kNoChange, kLFilmVastPiano),
    T("Film: Suspense", "Style Sets", "Low drone with distant metal.", "film,style,dark,tension,slow", kSynth, "Dark Matter", kNoChange, kLFilmSuspense),
    T("Film: Wonder", "Style Sets", "Celesta, harp and high strings.", "film,style,celesta,strings,orchestral", kModal, "Celesta", kNoChange, kLFilmWonder),
    T("Film: Elegy", "Style Sets", "Solo felt piano with cellos below.", "film,style,felt,strings,sad", kAcoustic, "Felt Plate", kVFilmElegy, kLFilmElegy),
    T("Film: Rising Tide", "Style Sets", "A filter that opens under held chords.", "film,style,sweep,big", kSynth, "Filter Tide", kNoChange, kLFilmRisingTide),
    T("Film: Memory", "Style Sets", "Old upright, tape hiss and a cloud of itself.", "film,style,lofi,particles,live", kAcoustic, "Attic Upright", kVFilmMemory, kLFilmMemory),
    T("Film: Epic Brass", "Style Sets", "Horns and low strings in unison.", "film,style,brass,big,orchestral", kSynth, "Soft French Horns", kVFilmEpicBrass, kLFilmEpicBrass),
    T("Jazz: Piano Trio", "Style Sets", "Grand, with a walking bass from the left hand.", "jazz,style,trio,walking,piano", kAcoustic, "Jazz Club", kNoChange, kLJazzPianoTrio),
    T("Jazz: Organ Trio", "Style Sets", "Percussive drawbars over a pedal bass.", "jazz,style,organ,trio", kOrgan, "Jimmy's Combo", kNoChange, kLJazzOrganTrio),
    T("Jazz: Vibes Quartet", "Style Sets", "Vibes on the right, tines on the left.", "jazz,style,vibes,electric", kModal, "Vibes with Motor", kNoChange, kLJazzVibesQuartet),
    T("Jazz: Fusion Keys", "Style Sets", "Phased tines with a round mono bass.", "jazz,style,fusion,electric", kElectric, "Phased Tine Ballad", kNoChange, kLJazzFusionKeys),
    T("Jazz: Late Set", "Style Sets", "Dark tines and brushes of reverb.", "jazz,style,electric,soft", kElectric, "Velvet Tine", kVJazzLateSet, kLJazzLateSet),
    T("Jazz: Bossa Keys", "Style Sets", "Soft nylon and warm tines.", "jazz,style,bossa,electric", kElectric, "Warm Tine Ballad", kNoChange, kLJazzBossaKeys),
    T("Jazz: Big Band Piano", "Style Sets", "Comping grand with reeds behind it.", "jazz,style,swing,piano", kAcoustic, "Player's Bench", kNoChange, kLJazzBigBandPiano),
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
    // The tempo belongs to the player, not the sound: the band and the arpeggiators share it, and a
    // change of patch in the middle of a song must not reset it. A patch that names one still can.
    next.set(ParamId::Tempo, store.get(ParamId::Tempo));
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

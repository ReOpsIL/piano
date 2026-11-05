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
 *   Electric Pianos, Tonewheel Organs, Studio Tools.
 *
 * Organ registrations are written as the conventional nine-digit drawbar
 * string (16' 5 1/3' 8' 4' 2 2/3' 2' 1 3/5' 1 1/3' 1') via the `bars()` helper.
 */
#include "core/Presets.h"

#include <array>

#include "core/Parameters.h"
#include "hk_engine.h"

namespace hk {
namespace {

using V = PresetValue;
constexpr int32_t kAcoustic = HK_INSTRUMENT_ACOUSTIC;
constexpr int32_t kElectric = HK_INSTRUMENT_ELECTRIC;
constexpr int32_t kOrgan = HK_INSTRUMENT_ORGAN;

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
constexpr std::array kChamber = std::to_array<V>({{"piano_size", 1.9f}, {"reverb_mix", 0.2f}, {"reverb_size", 0.45f}});
constexpr std::array kBaby = std::to_array<V>({{"piano_size", 1.55f}, {"reverb_mix", 0.16f}, {"reverb_size", 0.35f}, {"stereo_width", 0.85f}, {"volume", 3.0f}});
constexpr std::array kBallad = std::to_array<V>({{"hammer_hardness", 0.6f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}, {"reverb_decay", 2.8f}, {"stereo_width", 1.3f}, {"tone", 1.5f}});
constexpr std::array kBright = std::to_array<V>({{"hammer_hardness", 0.75f}, {"hammer_hardening", 0.7f}, {"soundboard_brightness", 0.4f}, {"tone", 3.0f}, {"reverb_mix", 0.14f}, {"reverb_size", 0.35f}, {"stereo_width", 1.2f}, {"volume", 1.5f}});
constexpr std::array kRock = std::to_array<V>({{"hammer_hardness", 0.85f}, {"hammer_hardening", 0.8f}, {"soundboard_brightness", 0.5f}, {"soundboard_body", 0.7f}, {"tone", 4.0f}, {"reverb_mix", 0.1f}, {"stereo_width", 1.1f}, {"volume", 2.5f}});
constexpr std::array kCinematic = std::to_array<V>({{"hammer_hardness", 0.4f}, {"reverb_mix", 0.5f}, {"reverb_size", 1.0f}, {"reverb_decay", 6.0f}, {"reverb_predelay", 40.0f}, {"tone", -1.0f}, {"sympathetic", 0.7f}});

// ---- Uprights & Vintage ---------------------------------------------------------------------
constexpr std::array kStudioUpright = std::to_array<V>({{"piano_size", 1.32f}, {"strike_point", 1.1f}, {"soundboard_resonance", 0.65f}, {"reverb_mix", 0.12f}, {"reverb_size", 0.25f}, {"reverb_decay", 0.9f}, {"stereo_width", 0.6f}, {"volume", 2.0f}});
constexpr std::array kParlour = std::to_array<V>({{"piano_size", 1.25f}, {"inharmonicity", 1.3f}, {"bridge_coupling", 1.6f}, {"sustain", 0.6f}, {"strike_point", 1.15f}, {"soundboard_resonance", 0.7f}, {"soundboard_brightness", -0.3f}, {"stereo_width", 0.5f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.2f}, {"reverb_decay", 0.9f}, {"volume", 4.0f}});
constexpr std::array kOldUpright = std::to_array<V>({{"piano_size", 1.3f}, {"unison_detune", 3.0f}, {"stretch", 0.5f}, {"sustain", 0.7f}, {"hammer_hardness", 0.7f}, {"soundboard_brightness", -0.2f}, {"tone", -1.0f}, {"mechanical_noise", 0.55f}, {"stereo_width", 0.5f}, {"volume", 2.0f}});
constexpr std::array kHonkyTonk = std::to_array<V>({{"piano_size", 1.35f}, {"unison_detune", 11.0f}, {"hammer_hardness", 0.8f}, {"bridge_coupling", 1.4f}, {"sustain", 0.7f}, {"stretch", 0.6f}, {"reverb_mix", 0.1f}, {"reverb_size", 0.2f}, {"tone", 2.0f}, {"volume", 3.5f}});
constexpr std::array kSaloon = std::to_array<V>({{"piano_size", 1.35f}, {"unison_detune", 6.0f}, {"hammer_hardness", 0.82f}, {"mechanical_noise", 0.6f}, {"hammer_knock", 0.55f}, {"reverb_mix", 0.15f}, {"reverb_size", 0.3f}, {"tone", 1.0f}, {"volume", 2.5f}});
constexpr std::array kPractice = std::to_array<V>({{"piano_size", 1.25f}, {"hammer_hardness", 0.18f}, {"hammer_mass", 1.4f}, {"tone", -4.0f}, {"mechanical_noise", 0.5f}, {"reverb_mix", 0.06f}, {"reverb_size", 0.15f}, {"volume", 2.0f}});

// ---- Felt & Creative --------------------------------------------------------------------------
constexpr std::array kFelt = std::to_array<V>({{"hammer_hardness", 0.06f}, {"hammer_hardening", 0.15f}, {"hammer_mass", 1.5f}, {"mechanical_noise", 0.65f}, {"hammer_knock", 0.55f}, {"damper_strength", 0.6f}, {"soundboard_brightness", -0.5f}, {"tone", -5.0f}, {"reverb_mix", 0.16f}, {"reverb_size", 0.3f}, {"volume", -2.0f}});
constexpr std::array kAmbientFelt = std::to_array<V>({{"hammer_hardness", 0.08f}, {"hammer_hardening", 0.15f}, {"hammer_mass", 1.5f}, {"mechanical_noise", 0.45f}, {"soundboard_brightness", -0.4f}, {"tone", -4.0f}, {"sympathetic", 0.8f}, {"reverb_mix", 0.55f}, {"reverb_size", 1.0f}, {"reverb_decay", 7.0f}, {"reverb_predelay", 30.0f}, {"volume", -1.5f}});
constexpr std::array kLullaby = std::to_array<V>({{"hammer_hardness", 0.15f}, {"hammer_hardening", 0.3f}, {"sympathetic", 0.8f}, {"tone", -3.0f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.55f}, {"reverb_decay", 2.5f}});
constexpr std::array kDreamHall = std::to_array<V>({{"sympathetic", 1.0f}, {"sustain", 1.6f}, {"reverb_mix", 0.45f}, {"reverb_size", 0.95f}, {"reverb_decay", 5.0f}, {"stereo_width", 1.4f}});
constexpr std::array kBellGrand = std::to_array<V>({{"inharmonicity", 2.5f}, {"strike_point", 0.65f}, {"hammer_hardness", 0.9f}, {"sustain", 1.4f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}});
constexpr std::array kPureStrings = std::to_array<V>({{"inharmonicity", 0.0f}, {"unison_detune", 0.0f}, {"stretch", 0.0f}, {"sustain", 2.0f}, {"reverb_mix", 0.25f}});
constexpr std::array kWideOpen = std::to_array<V>({{"stereo_width", 1.5f}, {"sympathetic", 0.75f}, {"reverb_mix", 0.28f}, {"reverb_size", 0.75f}, {"reverb_decay", 3.0f}, {"tone", 1.0f}});

// ---- Early Keyboards ----------------------------------------------------------------------------
constexpr std::array kFortepiano = std::to_array<V>({{"piano_size", 2.2f}, {"hammer_mass", 0.55f}, {"hammer_hardness", 0.8f}, {"hammer_hardening", 0.3f}, {"bridge_coupling", 1.6f}, {"sustain", 0.55f}, {"unison_detune", 1.0f}, {"soundboard_resonance", 0.3f}, {"stretch", 0.3f}, {"tuning_a4", 430.0f}, {"damper_strength", 1.6f}, {"reverb_mix", 0.2f}, {"reverb_size", 0.45f}, {"volume", 5.0f}});
constexpr std::array kHarpsichord = std::to_array<V>({{"excitation", 1.0f}, {"piano_size", 2.3f}, {"unison_detune", 1.2f}, {"inharmonicity", 0.4f}, {"sustain", 0.8f}, {"string_hf_damping", 0.6f}, {"soundboard_resonance", 0.65f}, {"soundboard_brightness", 0.4f}, {"tuning_a4", 415.0f}, {"stretch", 0.0f}, {"damper_strength", 1.4f}, {"sympathetic", 0.3f}, {"reverb_mix", 0.2f}, {"reverb_size", 0.45f}});
constexpr std::array kHarpsichord84 = std::to_array<V>({{"excitation", 1.0f}, {"octave_choir", 0.7f}, {"piano_size", 2.3f}, {"unison_detune", 1.2f}, {"inharmonicity", 0.4f}, {"sustain", 0.8f}, {"string_hf_damping", 0.6f}, {"soundboard_resonance", 0.65f}, {"soundboard_brightness", 0.4f}, {"tuning_a4", 415.0f}, {"stretch", 0.0f}, {"damper_strength", 1.4f}, {"sympathetic", 0.3f}, {"reverb_mix", 0.22f}, {"reverb_size", 0.5f}});
constexpr std::array kLute = std::to_array<V>({{"excitation", 1.0f}, {"piano_size", 2.3f}, {"unison_detune", 0.6f}, {"inharmonicity", 0.4f}, {"sustain", 0.4f}, {"string_hf_damping", 3.5f}, {"hammer_hardness", 0.35f}, {"soundboard_resonance", 0.6f}, {"tuning_a4", 415.0f}, {"stretch", 0.0f}, {"reverb_mix", 0.18f}, {"reverb_size", 0.35f}});

// ---- Electric Pianos ------------------------------------------------------------------------------
constexpr std::array<V, 0> kTineStage{};
constexpr std::array kTineSuitcase = std::to_array<V>({{"ep_tremolo_depth", 0.6f}, {"ep_tremolo_rate", 4.8f}, {"ep_drive", 0.1f}, {"ep_bass", 2.0f}, {"reverb_mix", 0.15f}});
constexpr std::array kTineBell = std::to_array<V>({{"ep_bell", 0.9f}, {"ep_hardness", 0.8f}, {"ep_pickup_symmetry", 0.25f}, {"ep_treble", 4.0f}, {"reverb_mix", 0.22f}});
constexpr std::array kTineMellow = std::to_array<V>({{"ep_bell", 0.2f}, {"ep_hardness", 0.3f}, {"ep_treble", -4.0f}, {"ep_pickup_symmetry", 0.6f}, {"ep_pickup_proximity", 0.3f}, {"reverb_mix", 0.18f}});
constexpr std::array kTineBark = std::to_array<V>({{"ep_pickup_proximity", 0.9f}, {"ep_pickup_symmetry", 0.8f}, {"ep_drive", 0.35f}, {"ep_hardness", 0.7f}, {"ep_bass", 1.0f}, {"reverb_mix", 0.1f}});
constexpr std::array kTine80s = std::to_array<V>({{"ep_bell", 1.0f}, {"ep_hardness", 0.9f}, {"ep_pickup_symmetry", 0.2f}, {"ep_treble", 6.0f}, {"ep_bass", -2.0f}, {"ep_tremolo_depth", 0.18f}, {"ep_tremolo_rate", 6.5f}, {"reverb_mix", 0.28f}, {"reverb_size", 0.6f}});
constexpr std::array kReedClassic = std::to_array<V>({{"ep_type", 1.0f}, {"ep_pickup_proximity", 0.5f}, {"reverb_mix", 0.14f}, {"volume", 2.0f}});
constexpr std::array kReedGrowl = std::to_array<V>({{"ep_type", 1.0f}, {"ep_pickup_proximity", 0.9f}, {"ep_drive", 0.4f}, {"ep_hardness", 0.7f}, {"reverb_mix", 0.1f}});
constexpr std::array kReedTremolo = std::to_array<V>({{"ep_type", 1.0f}, {"ep_tremolo_depth", 0.55f}, {"ep_tremolo_rate", 5.5f}, {"ep_tremolo_stereo", 0.0f}, {"reverb_mix", 0.16f}, {"volume", 4.5f}});
constexpr std::array kElectricGrand = std::to_array<V>({{"piano_size", 1.75f}, {"soundboard_body", 0.08f}, {"sustain", 0.7f}, {"hammer_hardness", 0.75f}, {"unison_detune", 2.5f}, {"sympathetic", 0.2f}, {"tone", 3.0f}, {"reverb_mix", 0.12f}, {"stereo_width", 0.7f}, {"volume", 6.0f}});

// ---- Tonewheel Organs -----------------------------------------------------------------------------
constexpr auto kOrganFull = organ("888888888", std::to_array<V>({{"rotary_speed", 1.0f}, {"organ_drive", 0.3f}, {"vibrato_mode", 6.0f}, {"volume", -3.5f}}));
constexpr auto kOrganJazz = organ("888000000", std::to_array<V>({{"perc_on", 1.0f}, {"perc_harmonic", 1.0f}, {"perc_decay", 0.0f}, {"vibrato_mode", 6.0f}, {"key_click", 0.6f}}));
constexpr auto kOrganGospel = organ("888800008", std::to_array<V>({{"vibrato_mode", 6.0f}, {"rotary_speed", 1.0f}, {"organ_drive", 0.2f}, {"volume", -3.0f}}));
constexpr auto kOrganRock = organ("888000000", std::to_array<V>({{"organ_drive", 0.75f}, {"rotary_speed", 1.0f}, {"key_click", 0.7f}, {"rotary_mic_distance", 0.25f}}));
constexpr auto kOrganBlues = organ("888800000", std::to_array<V>({{"perc_on", 1.0f}, {"perc_harmonic", 0.0f}, {"vibrato_mode", 6.0f}, {"organ_drive", 0.25f}, {"volume", -3.0f}}));
constexpr auto kOrganBallad = organ("008800000", std::to_array<V>({{"vibrato_mode", 5.0f}, {"key_click", 0.2f}, {"organ_tone", 0.45f}, {"reverb_mix", 0.25f}, {"volume", 1.5f}}));
constexpr auto kOrganSoul = organ("888600000", std::to_array<V>({{"vibrato_mode", 6.0f}, {"rotary_speed", 1.0f}, {"organ_drive", 0.35f}, {"volume", -3.0f}}));
constexpr auto kOrganReggae = organ("008000000", std::to_array<V>({{"perc_on", 1.0f}, {"perc_harmonic", 1.0f}, {"perc_decay", 0.0f}, {"rotary_mix", 0.0f}, {"key_click", 0.3f}}));
constexpr auto kOrganFlute = organ("008000000", std::to_array<V>({{"key_click", 0.25f}, {"leakage", 0.15f}, {"rotary_speed", 0.0f}, {"reverb_mix", 0.22f}, {"volume", 3.5f}}));
constexpr auto kOrganPad = organ("838000000", std::to_array<V>({{"vibrato_mode", 3.0f}, {"key_click", 0.1f}, {"organ_tone", 0.4f}, {"reverb_mix", 0.3f}, {"reverb_size", 0.7f}}));
constexpr auto kOrganWhistle = organ("800000008", std::to_array<V>({{"rotary_speed", 1.0f}, {"key_click", 0.5f}, {"volume", 1.5f}}));
constexpr auto kOrganModern = organ("888500000", std::to_array<V>({{"leakage", 0.05f}, {"key_click", 0.3f}, {"perc_on", 1.0f}, {"perc_volume", 1.0f}, {"vibrato_mode", 6.0f}, {"organ_drive", 0.15f}}));
constexpr auto kOrganChurch = organ("868868868", std::to_array<V>({{"rotary_mix", 0.0f}, {"vibrato_mode", 2.0f}, {"key_click", 0.15f}, {"reverb_mix", 0.45f}, {"reverb_size", 1.0f}, {"reverb_decay", 4.5f}, {"volume", -5.0f}}));

// ---- Studio Tools ---------------------------------------------------------------------------------
constexpr std::array kAnechoic = std::to_array<V>({{"reverb_mix", 0.0f}, {"mechanical_noise", 0.0f}, {"hammer_knock", 0.0f}});
constexpr std::array kDryStrings = std::to_array<V>({{"reverb_mix", 0.0f}, {"soundboard_body", 0.0f}, {"sympathetic", 0.0f}, {"mechanical_noise", 0.0f}, {"hammer_knock", 0.0f}, {"volume", 3.5f}});

#define P(name, cat, desc, tags, inst, values) Preset{name, cat, desc, tags, inst, values}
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
    P("Saloon", "Uprights & Vintage", "Bar-room upright with a clattering action.", "saloon,western,detuned,noisy", kAcoustic, kSaloon),
    P("Practice Upright", "Uprights & Vintage", "Upright with the practice rail engaged: soft and muffled.", "upright,soft,muted,practice", kAcoustic, kPractice),

    P("Felt Piano", "Felt & Creative", "Muted felt piano: soft, breathy and close, with audible mechanics.", "felt,muted,intimate,lofi", kAcoustic, kFelt),
    P("Ambient Felt", "Felt & Creative", "Felt piano floating in a long, dark reverb.", "felt,ambient,reverb,soft", kAcoustic, kAmbientFelt),
    P("Lullaby", "Felt & Creative", "Gentle, round and resonant.", "soft,warm,sympathetic", kAcoustic, kLullaby),
    P("Dream Hall", "Felt & Creative", "Every string open, long sustain, huge space.", "ambient,sympathetic,reverb,wide", kAcoustic, kDreamHall),
    P("Bell Grand", "Felt & Creative", "Extremely stiff strings struck near the end: metallic, bell-like.", "bell,metallic,experimental", kAcoustic, kBellGrand),
    P("Pure Strings", "Felt & Creative", "Perfectly harmonic, perfectly tuned strings: an impossible piano.", "harmonic,synthetic,experimental", kAcoustic, kPureStrings),
    P("Wide Open", "Felt & Creative", "Extra-wide stereo with open sympathetic resonance.", "wide,stereo,resonant", kAcoustic, kWideOpen),

    P("Fortepiano", "Early Keyboards", "Viennese fortepiano c. 1800: light leather hammers, quick decay, A = 430 Hz.", "classical,period,mozart,beethoven", kAcoustic, kFortepiano),
    P("Harpsichord 8'", "Early Keyboards", "Two 8' choirs plucked by quills, A = 415 Hz.", "baroque,bach,plucked", kAcoustic, kHarpsichord),
    P("Harpsichord 8' + 4'", "Early Keyboards", "Full registration with the bright 4' octave choir.", "baroque,plucked,bright,full", kAcoustic, kHarpsichord84),
    P("Lute Stop", "Early Keyboards", "Harpsichord with the buff stop: muted, lute-like plucks.", "baroque,plucked,muted,lute", kAcoustic, kLute),

    P("Tine Stage", "Electric Pianos", "Classic tine electric piano straight into the amp.", "tine,classic,soul,funk", kElectric, kTineStage),
    P("Tine Suitcase", "Electric Pianos", "Tine piano with the stereo vibrato of a suitcase amp.", "tine,tremolo,stereo,soul", kElectric, kTineSuitcase),
    P("Tine Bell", "Electric Pianos", "Hard tips and an offset pickup: glassy bell attack.", "tine,bell,bright", kElectric, kTineBell),
    P("Tine Mellow", "Electric Pianos", "Soft tips, rolled-off treble: warm and round.", "tine,mellow,warm,jazz", kElectric, kTineMellow),
    P("Tine Bark", "Electric Pianos", "Tines close to the pickups into a pushed amp: growling attack.", "tine,bark,drive,funk,rock", kElectric, kTineBark),
    P("Tine Eighties", "Electric Pianos", "Bright, bell-heavy tines with a shimmer of tremolo.", "tine,80s,bright,ballad", kElectric, kTine80s),
    P("Reed Classic", "Electric Pianos", "Steel-reed electric piano with its nasal, singing tone.", "reed,classic,soul,pop", kElectric, kReedClassic),
    P("Reed Growl", "Electric Pianos", "Reeds hit hard into an overdriven amp.", "reed,drive,rock,growl", kElectric, kReedGrowl),
    P("Reed Tremolo", "Electric Pianos", "Reed piano through its built-in tremolo.", "reed,tremolo,vintage", kElectric, kReedTremolo),
    P("Electric Grand", "Electric Pianos", "Strung piano with pickups instead of a soundboard: bright and tight.", "electric grand,pickup,80s", kAcoustic, kElectricGrand),

    P("Full Organ", "Tonewheel Organs", "All drawbars out (888888888), fast rotor, a touch of drive.", "organ,full,rock,gospel", kOrgan, kOrganFull),
    P("Jazz Percussion", "Tonewheel Organs", "888000000 with third-harmonic percussion and chorus.", "organ,jazz,percussion", kOrgan, kOrganJazz),
    P("Gospel", "Tonewheel Organs", "888800008 with chorus and a spinning rotor.", "organ,gospel,church,soul", kOrgan, kOrganGospel),
    P("Rock Overdrive", "Tonewheel Organs", "Gritty first three drawbars through a cooking preamp.", "organ,rock,drive,distortion", kOrgan, kOrganRock),
    P("Blues Shuffle", "Tonewheel Organs", "888800000 with second-harmonic percussion.", "organ,blues,percussion", kOrgan, kOrganBlues),
    P("Soul Chorus", "Tonewheel Organs", "888600000, chorus and fast rotor.", "organ,soul,chorus,rotary", kOrgan, kOrganSoul),
    P("Ballad Organ", "Tonewheel Organs", "Soft 8' and 4' with chorus: a quiet pad.", "organ,soft,ballad,pad", kOrgan, kOrganBallad),
    P("Reggae Bubble", "Tonewheel Organs", "Short percussive 8' for skank and bubble patterns.", "organ,reggae,percussion,dry", kOrgan, kOrganReggae),
    P("Flute 8'", "Tonewheel Organs", "A single pure drawbar on a slow rotor.", "organ,flute,pure,soft", kOrgan, kOrganFlute),
    P("Sub Pad", "Tonewheel Organs", "838000000 with vibrato: dark and wide.", "organ,pad,dark", kOrgan, kOrganPad),
    P("Whistle", "Tonewheel Organs", "16' and 1' only: hollow and whistling.", "organ,thin,whistle", kOrgan, kOrganWhistle),
    P("Modern Tonewheel", "Tonewheel Organs", "Clean modern tonewheel clone: low leakage, soft percussion.", "organ,modern,clean,percussion", kOrgan, kOrganModern),
    P("Chapel", "Tonewheel Organs", "Stationary speaker, light vibrato, stone room.", "organ,church,reverb,classical", kOrgan, kOrganChurch),

    P("Anechoic", "Studio Tools", "Strings and soundboard only: no room, no mechanical noise.", "dry,analysis,reference", kAcoustic, kAnechoic),
    P("Dry Strings", "Studio Tools", "Bare string vibration without soundboard or room.", "dry,strings,analysis", kAcoustic, kDryStrings),
});
#undef P
// clang-format on

}  // namespace

std::span<const Preset> factoryPresets() noexcept { return kPresets; }

bool applyPreset(ParameterStore& store, int32_t index) noexcept {
    if (index < 0 || index >= static_cast<int32_t>(kPresets.size())) return false;
    const Preset& preset = kPresets[static_cast<size_t>(index)];
    store.resetToDefaults();
    store.set(ParamId::Instrument, static_cast<float>(preset.instrument));
    for (const PresetValue& v : preset.values) {
        const int32_t p = findParam(v.paramId);
        if (p >= 0) store.set(static_cast<ParamId>(p), v.value);
    }
    return true;
}

}  // namespace hk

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
constexpr uint32_t kChoice = HK_PARAM_FLAG_CHOICE;
constexpr uint32_t kToggle = HK_PARAM_FLAG_TOGGLE;
constexpr uint32_t kDrawbar = HK_PARAM_FLAG_DRAWBAR | HK_PARAM_FLAG_INTEGER;
constexpr uint32_t kHidden = HK_PARAM_FLAG_HIDDEN;
constexpr uint32_t kAdvanced = HK_PARAM_FLAG_ADVANCED;
constexpr uint32_t A = kMaskAcoustic;
constexpr uint32_t E = kMaskElectric;
constexpr uint32_t O = kMaskOrgan;
constexpr uint32_t Y = kMaskSynth;
constexpr uint32_t P = kMaskParticles;
constexpr uint32_t M = kMaskModal;
constexpr uint32_t G = kMaskGuitar;
constexpr uint32_t D = kMaskDrums;
constexpr const char* kSceneNames = "Off|Rain|Wind|Ocean|Room|Vinyl|Storm|Stream|Fire|Forest|Night|Cave|City|Cafe|"
    "Roof Rain|Waterfall|Beach|Harbour|Snowstorm|Far Thunder|Jungle|Pond|Chimes|Temple|Train|Cabin|Clock|Radio|"
    "Underwater|Space|Audience";
constexpr uint32_t ALL = kMaskAll;

constexpr std::array<GroupSpec, kNumGroups> kGroups = {{
    {"Hammer", A}, {"Strings", A}, {"Scale", A}, {"Soundboard", A}, {"Case", A}, {"Microphones", A}, {"Action", A},
    {"Mechanism", E}, {"Pickup", E}, {"Amp", E}, {"Effects", ALL},
    {"Drawbars", O}, {"Percussion", O}, {"Vibrato", O}, {"Rotary", O | E}, {"Organ", O},
    {"Oscillators", Y}, {"Filter", Y}, {"Envelope", Y}, {"Poly Mod", Y}, {"Modulation", Y}, {"Voices", Y}, {"Particles", P}, {"Mallet", M},
    {"Guitar", G}, {"Guitar Strings", G}, {"Guitar Body", G}, {"Drums", D}, {"Drum Mix", D}, {"Tempo", ALL}, {"Arpeggiator", ALL}, {"Keyboard", ALL}, {"Tuning", ALL}, {"Ambience", ALL}, {"Surroundings", ALL}, {"Room", ALL}, {"Output", ALL},
    // The acoustic piano's calibration, shown only in the voicing panel.
    {"Hammer Physics", A}, {"String Physics", A}, {"Bridge Physics", A}, {"Board Physics", A},
}};

/** Drawbar row: footage label, default setting. */
constexpr ParamSpec drawbar(const char* id, const char* name, const char* description, float def) {
    return {id, name, "Drawbars", "", description, 0.0f, 8.0f, def, kDrawbar, S::Live, O, nullptr};
}

constexpr std::array<ParamSpec, kParamCount> kTable = {{
    // ---- Hammer (acoustic) -----------------------------------------------------------------
    {"hammer_hardness", "Hardness", "Hammer", "",
     "Stiffness of the hammer felt (or plectrum). Harder gives a shorter contact and a brighter tone.",
     0.0f, 1.0f, 0.5f, 0, S::Live, A},
    {"hammer_hardening", "Hardening", "Hammer", "",
     "How much the felt stiffens as you play louder (felt is strongly non-linear).",
     0.0f, 1.0f, 0.5f, 0, S::Live, A},
    {"hammer_mass", "Mass", "Hammer", "x",
     "Hammer mass relative to a concert grand. Heavier hammers stay longer on the string: rounder, darker.",
     0.5f, 2.0f, 1.0f, kLog, S::Live, A},
    {"strike_point", "Strike Point", "Hammer", "x",
     "Where the hammer hits along the string, relative to the standard 1/8 ratio. Shapes which partials are excited.",
     0.6f, 1.6f, 1.0f, kRebuild, S::KeyModel, A},
    {"velocity_curve", "Velocity Curve", "Keyboard", "",
     "Response curve from key velocity to loudness. Below 1 is more sensitive, above 1 needs harder playing.",
     0.4f, 2.5f, 1.0f, kLog, S::Live, A | E | Y | P | M | G | D},

    // ---- Strings (acoustic) ----------------------------------------------------------------
    {"inharmonicity", "Inharmonicity", "Strings", "x",
     "String stiffness. Stretches the upper partials sharp, the signature of a real piano string.",
     0.0f, 2.5f, 1.0f, kRebuild, S::KeyModel, A},
    {"unison_detune", "Unison Width", "Strings", "ct",
     "Detuning between the 2-3 strings of a note. Small values give a living chorus, large values a honky-tonk.",
     0.0f, 20.0f, 0.5f, kRebuild, S::KeyModel, A},
    {"bridge_coupling", "Coupling", "Strings", "x",
     "How strongly the strings drive the bridge: more coupling means a louder, faster-decaying prompt sound.",
     0.25f, 4.0f, 1.0f, kLog | kRebuild, S::KeyModel, A},
    {"sustain", "Sustain", "Strings", "x",
     "Scales the internal losses of the strings: the length of the aftersound.",
     0.25f, 4.0f, 1.0f, kLog | kRebuild, S::KeyModel, A},
    {"string_hf_damping", "HF Damping", "Strings", "x",
     "Frequency-dependent string losses. Higher values make upper partials die away faster.",
     0.25f, 4.0f, 1.0f, kLog | kRebuild, S::KeyModel, A},

    // ---- Soundboard (acoustic) -------------------------------------------------------------
    {"soundboard_resonance", "Resonance", "Soundboard", "",
     "Ring time of the soundboard modes (lower internal damping of the spruce board).",
     0.0f, 1.0f, 0.5f, kRebuild, S::Soundboard, A},
    {"soundboard_brightness", "Brightness", "Soundboard", "",
     "Radiation balance of the soundboard between warm low modes and airy high modes.",
     -1.0f, 1.0f, 0.0f, kRebuild | kBipolar, S::Soundboard, A},
    {"soundboard_body", "Body", "Soundboard", "",
     "Amount of sound radiated through the soundboard versus the direct string sound.",
     0.0f, 1.0f, 0.85f, 0, S::Live, A},
    {"sympathetic", "Sympathetic", "Soundboard", "",
     "String coupling through the bridge: sounding notes exchange energy, open strings resonate (sustain pedal).",
     0.0f, 1.0f, 0.5f, 0, S::Live, A},

    // ---- Action (acoustic) -----------------------------------------------------------------
    {"damper_strength", "Dampers", "Action", "x",
     "Efficiency of the damper felts when a key is released.",
     0.25f, 3.0f, 1.0f, kLog, S::Live, A},
    {"damper_time", "Damper Time", "Action", "ms",
     "How long the damper takes to settle onto the strings after release.",
     5.0f, 200.0f, 35.0f, kLog, S::Live, A},
    {"mechanical_noise", "Mechanics", "Action", "",
     "Level of the key release, damper and pedal noises, once Pedal Noise is on.",
     0.0f, 1.0f, 0.3f, 0, S::Live, A},
    {"hammer_knock", "Knock", "Action", "",
     "Level of the hammer and key-bed knock, once Hammer Noise is on.",
     0.0f, 1.0f, 0.55f, 0, S::Live, A},

    // ---- Tuning ------------------------------------------------------------------------------
    {"tuning_a4", "A4", "Tuning", "Hz",
     "Concert pitch of A4 (415 Hz for baroque, 430 Hz classical, 440 Hz modern).",
     415.0f, 466.0f, 440.0f, kRebuild, S::KeyModel, ALL & ~D},
    {"stretch", "Stretch", "Tuning", "x",
     "Octave stretching applied by piano tuners to compensate for inharmonicity (1 = typical concert tuning).",
     0.0f, 2.0f, 1.0f, kRebuild, S::KeyModel, A},

    // ---- Room --------------------------------------------------------------------------------
    {"reverb_mix", "Mix", "Room", "", "Level of the room reverberation.",
     0.0f, 1.0f, 0.2f, 0, S::Live, ALL},
    {"reverb_size", "Size", "Room", "", "Room dimensions, from a small studio to a concert hall.",
     0.0f, 1.0f, 0.5f, 0, S::Live, ALL},
    {"reverb_decay", "Decay", "Room", "s", "Reverberation time (RT60) of the room.",
     0.3f, 10.0f, 2.2f, kLog, S::Live, ALL},
    {"reverb_damping", "Damping", "Room", "", "High-frequency absorption of the room surfaces.",
     0.0f, 1.0f, 0.5f, 0, S::Live, ALL},
    {"reverb_predelay", "Pre-delay", "Room", "ms", "Delay before the first reflections arrive.",
     0.0f, 80.0f, 12.0f, 0, S::Live, ALL},

    // ---- Output ------------------------------------------------------------------------------
    {"stereo_width", "Width", "Output", "",
     "Stereo spread (keyboard spread for pianos, speaker spread for the organ).",
     0.0f, 1.5f, 1.0f, 0, S::Live, ALL},
    {"tone", "Tone", "Output", "dB", "Tilt equaliser: negative is darker, positive is brighter.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, ALL},
    {"volume", "Volume", "Output", "dB", "Master output level.",
     -40.0f, 12.0f, 0.0f, 0, S::Live, ALL},
    {"polyphony", "Polyphony", "Keyboard", "",
     "Maximum number of simultaneously sounding keys (the quietest are released first).",
     8.0f, 88.0f, 64.0f, kInt, S::Live, A | E | Y | M},

    // ---- Instrument selection (hidden; set by presets) ---------------------------------------
    {"instrument", "Instrument", "Output", "",
     "Active instrument engine.",
     0.0f, 7.0f, 0.0f, kChoice | kHidden, S::Live, ALL,
     "Acoustic Piano|Electric Piano|Tonewheel Organ|Synthesizer|Particles|Mallets|Guitar|Drums"},

    // ---- Acoustic additions --------------------------------------------------------------------
    {"piano_size", "Piano Size", "Scale", "m",
     "Length of the whole instrument: 1.2 m upright ... 2.74 m concert grand. Moves the strings, soundboard and case together.",
     1.1f, 3.1f, 2.74f, kRebuild, S::KeyModelAndSoundboard, A},
    {"excitation", "Action Type", "Hammer", "",
     "Felt hammer (piano) or quill plectrum that plucks the string (harpsichord).",
     0.0f, 1.0f, 0.0f, kChoice, S::Live, A, "Hammer|Plectrum"},
    {"octave_choir", "4' Choir", "Strings", "",
     "Level of an extra set of strings tuned an octave higher (harpsichord 4' stop).",
     0.0f, 1.0f, 0.0f, kRebuild, S::KeyModel, A},

    // ---- Electric piano ---------------------------------------------------------------------
    {"ep_type", "Generator", "Mechanism", "",
     "Tine and tonebar struck by a neoprene hammer (magnetic pickup), or a steel reed with an electrostatic pickup.",
     0.0f, 1.0f, 0.0f, kChoice, S::Live, E, "Tine|Reed"},
    {"ep_hardness", "Hammer Tip", "Mechanism", "",
     "Hardness of the hammer tip: soft and round to hard and percussive.",
     0.0f, 1.0f, 0.5f, 0, S::Live, E},
    {"ep_bell", "Bell", "Mechanism", "",
     "Level of the tine's inharmonic overtones: the bell-like attack.",
     0.0f, 1.0f, 0.5f, 0, S::Live, E},
    {"ep_decay", "Sustain", "Mechanism", "x",
     "Decay time of the tines or reeds.",
     0.3f, 3.0f, 1.0f, kLog, S::Live, E},
    {"ep_tonebar", "Tonebar", "Mechanism", "",
     "Coupling to the tonebar resonator: sustain and slow beating.",
     0.0f, 1.0f, 0.5f, 0, S::Live, E},
    {"ep_damper", "Damper", "Mechanism", "x",
     "Strength of the felt dampers when keys are released.",
     0.3f, 3.0f, 1.0f, kLog, S::Live, E},
    {"ep_pickup_symmetry", "Symmetry", "Pickup", "",
     "Offset of the tine relative to the pickup centre. Centred is hollow and octave-heavy; offset adds fundamental and even harmonics.",
     0.0f, 1.0f, 0.45f, 0, S::Live, E},
    {"ep_pickup_proximity", "Proximity", "Pickup", "",
     "Distance between tine/reed and pickup. Closer drives the pickup non-linearity: bark and growl.",
     0.0f, 1.0f, 0.45f, 0, S::Live, E},
    {"ep_drive", "Drive", "Amp", "", "Amplifier overdrive.",
     0.0f, 1.0f, 0.12f, 0, S::Live, E},
    {"ep_bass", "Bass", "Amp", "dB", "Amplifier bass control.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, E},
    {"ep_treble", "Treble", "Amp", "dB", "Amplifier treble control.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, E},
    {"ep_tremolo_depth", "Tremolo", "Amp", "", "Depth of the amplifier tremolo / auto-pan.",
     0.0f, 1.0f, 0.0f, 0, S::Live, E},
    {"ep_tremolo_rate", "Rate", "Amp", "Hz", "Tremolo speed.",
     1.0f, 10.0f, 4.5f, kLog, S::Live, E},
    {"ep_tremolo_stereo", "Stereo Pan", "Amp", "",
     "Tremolo as stereo auto-pan (suitcase style) instead of mono volume modulation.",
     0.0f, 1.0f, 1.0f, kToggle, S::Live, E},

    // ---- Tonewheel organ ----------------------------------------------------------------------
    drawbar("drawbar_16", "16'", "Sub-octave (brown).", 8.0f),
    drawbar("drawbar_5_1_3", "5\u2153'", "Sub-third: fifth above the sub-octave (brown).", 8.0f),
    drawbar("drawbar_8", "8'", "Fundamental (white).", 8.0f),
    drawbar("drawbar_4", "4'", "Octave (white).", 0.0f),
    drawbar("drawbar_2_2_3", "2\u2154'", "Twelfth (black).", 0.0f),
    drawbar("drawbar_2", "2'", "Fifteenth, two octaves up (white).", 0.0f),
    drawbar("drawbar_1_3_5", "1\u2157'", "Seventeenth (black).", 0.0f),
    drawbar("drawbar_1_1_3", "1\u2153'", "Nineteenth (black).", 0.0f),
    drawbar("drawbar_1", "1'", "Twenty-second, three octaves up (white).", 0.0f),
    {"perc_on", "Percussion", "Percussion", "",
     "Decaying harmonic added to the attack of detached notes (single-trigger: legato notes do not retrigger).",
     0.0f, 1.0f, 0.0f, kToggle, S::Live, O},
    {"perc_harmonic", "Harmonic", "Percussion", "", "Percussion pitch: 4' (second) or 2 2/3' (third).",
     0.0f, 1.0f, 1.0f, kChoice, S::Live, O, "Second|Third"},
    {"perc_decay", "Decay", "Percussion", "", "Percussion decay time.",
     0.0f, 1.0f, 0.0f, kChoice, S::Live, O, "Fast|Slow"},
    {"perc_volume", "Level", "Percussion", "", "Percussion level.",
     0.0f, 1.0f, 0.0f, kChoice, S::Live, O, "Normal|Soft"},
    {"vibrato_mode", "Scanner", "Vibrato", "",
     "Scanner vibrato (V1-V3) or chorus (C1-C3, vibrato mixed with the dry signal).",
     0.0f, 6.0f, 0.0f, kChoice, S::Live, O, "Off|V1|V2|V3|C1|C2|C3"},
    {"key_click", "Key Click", "Organ", "",
     "Contact click when the nine busbar contacts of a key close and open.",
     0.0f, 1.0f, 0.5f, 0, S::Live, O},
    {"leakage", "Leakage", "Organ", "",
     "Crosstalk of neighbouring tonewheels: the faint breath behind a vintage tonewheel organ.",
     0.0f, 1.0f, 0.3f, 0, S::Live, O},
    {"organ_drive", "Overdrive", "Organ", "", "Tube preamp overdrive.",
     0.0f, 1.0f, 0.1f, 0, S::Live, O},
    {"organ_tone", "Tone", "Organ", "", "Treble control of the organ preamp.",
     0.0f, 1.0f, 0.6f, 0, S::Live, O},
    {"rotary_speed", "Speed", "Rotary", "",
     "Rotary speaker speed (mod wheel toggles Slow/Fast). The rotors accelerate and brake with real inertia.",
     0.0f, 2.0f, 0.0f, kChoice, S::Live, O | E, "Slow|Fast|Stop"},
    {"rotary_mix", "Amount", "Rotary", "", "Rotary speaker versus direct (stationary) amplifier.",
     0.0f, 1.0f, 1.0f, 0, S::Live, O},
    {"rotary_balance", "Horn/Drum", "Rotary", "", "Level balance between the treble horn and the bass drum.",
     -1.0f, 1.0f, 0.0f, kBipolar, S::Live, O},
    {"rotary_mic_distance", "Mic Distance", "Rotary", "",
     "Microphone distance: close is wide and swirling, far is softer with more cabinet and room.",
     0.0f, 1.0f, 0.4f, 0, S::Live, O},

    // ---- Acoustic: string non-linearity -------------------------------------------------------
    {"phantom", "Phantom", "Strings", "",
     "Longitudinal string vibration and phantom partials: the metallic clang of the bass, growing with playing strength.",
     0.0f, 1.0f, 0.5f, 0, S::Live, A},

    // ---- Effects rack (every part) ------------------------------------------------------------
    {"fx_phaser", "Phaser", "Effects", "", "Six-stage phaser: the swooshing sweep of 70s records.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"fx_phaser_rate", "Phaser Rate", "Effects", "Hz", "Speed of the phaser sweep.",
     0.05f, 5.0f, 0.5f, kLog, S::Live, ALL},
    {"fx_chorus", "Chorus", "Effects", "", "Stereo bucket-brigade chorus (80s ballads, neo-soul).",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"fx_chorus_rate", "Chorus Rate", "Effects", "Hz", "Speed of the chorus modulation.",
     0.1f, 5.0f, 0.6f, kLog, S::Live, ALL},
    {"fx_delay", "Echo", "Effects", "", "Level of the tape-style ping-pong echo.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"fx_delay_time", "Echo Time", "Effects", "ms", "Time between echoes.",
     40.0f, 990.0f, 375.0f, kLog, S::Live, ALL},
    {"fx_delay_feedback", "Repeats", "Effects", "", "Echo feedback (number of repeats).",
     0.0f, 0.9f, 0.35f, 0, S::Live, ALL},
    {"fx_rotary", "Amount", "Rotary", "", "Electric piano through a rotary speaker (speed: Slow/Fast, mod wheel).",
     0.0f, 1.0f, 0.0f, 0, S::Live, E},

    // ---- Acoustic: noise switches -----------------------------------------------------------------
    {"pedal_noise", "Pedal Noise", "Action", "",
     "Sustain-pedal thump, damper swish and dampers landing as keys rise. Off by default (level: Mechanics).",
     0.0f, 1.0f, 0.0f, kToggle, S::Live, A},
    {"hammer_noise", "Hammer Noise", "Action", "",
     "Audible hammer and key-bed knock. Off by default; the case still rings at each strike (level: Knock).",
     0.0f, 1.0f, 0.0f, kToggle, S::Live, A},

    // ---- Master EQ -----------------------------------------------------------------------------
    {"eq_low", "Low", "Output", "dB", "Master low shelf, below 200 Hz.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, ALL},
    {"eq_mid", "Mid", "Output", "dB", "Master mid band, around 1 kHz.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, ALL},
    {"eq_high", "High", "Output", "dB", "Master high shelf, above 4 kHz.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, ALL},

    // ---- Temperament (a tonewheel organ's pitches are fixed by its gears) -----------------------
    {"temperament", "Temperament", "Tuning", "",
     "Historical tuning, or a scale's tuning from another tradition: maqam quarter tones, a raga's "
     "intonation, gamelan slendro and pelog. Older temperaments make some keys sweeter and others "
     "rougher; the others are tuned on the key below. A stays put.",
     0.0f, 12.0f, 0.0f, kChoice | kRebuild, S::KeyModel, A | E | Y | P | M | G,
     "Equal|Pyth.|Meantone|Werck.|Kirnb.|Vallotti|Just|Rast|Bayati|Sikah|Raga|Slendro|Pelog"},
    {"temperament_key", "Key", "Tuning", "",
     "The key the temperament is centred on: its sweetest key.",
     0.0f, 11.0f, 0.0f, kChoice | kRebuild, S::KeyModel, A | E | Y | P | M | G,
     "C|D♭|D|E♭|E|F|F♯|G|A♭|A|B♭|B"},

    // ---- Acoustic: advanced model values -------------------------------------------------------
    {"single_strings_top", "1 String To", "Strings", "note",
     "Highest key with one string per note. A grand changes to two strings at F1; a single "
     "harpsichord register has one string on every key. Below A0 means none.",
     20.0f, 108.0f, 28.0f, kInt | kRebuild | kAdvanced, S::KeyModel, A},
    {"double_strings_top", "2 Strings To", "Strings", "note",
     "Highest key with two strings per note; keys above it have three.",
     21.0f, 108.0f, 41.0f, kInt | kRebuild | kAdvanced, S::KeyModel, A},
    {"polarization", "Polarisation", "Strings", "",
     "Energy in the string's sideways vibration, which barely moves the board and so rings on.",
     0.0f, 0.4f, 0.12f, kRebuild | kAdvanced, S::KeyModel, A},
    {"bridge_reactance", "Reactance", "Strings", "",
     "How far the bridge pulls unison strings in frequency: changes the beating between them.",
     0.0f, 1.0f, 0.3f, kRebuild | kAdvanced, S::KeyModel, A},
    {"admittance_spread", "Irregularity", "Soundboard", "",
     "How unevenly the board loads each partial. Real boards are never smooth.",
     0.0f, 0.6f, 0.15f, kRebuild | kAdvanced, S::KeyModel, A},
    {"hammer_imbalance", "Felt Wear", "Hammer", "",
     "How unevenly the hammer meets the strings of a note, which feeds the aftersound.",
     0.0f, 0.5f, 0.08f, kRebuild | kAdvanced, S::KeyModel, A},
    {"board_onset", "Onset", "Soundboard", "ms",
     "Time the soundboard takes to build up after the strike.",
     0.0f, 20.0f, 6.0f, kRebuild | kAdvanced, S::Soundboard, A},

    // ---- Synthesizer -----------------------------------------------------------------------------
    {"synth_wave1", "Osc 1", "Oscillators", "", "Waveform of the first oscillator.",
     0.0f, 3.0f, 0.0f, kChoice, S::Live, Y, "Saw|Sq|Tri|Sin"},
    {"synth_wave2", "Osc 2", "Oscillators", "", "Waveform of the second oscillator.",
     0.0f, 3.0f, 0.0f, kChoice, S::Live, Y, "Saw|Sq|Tri|Sin"},
    {"synth_osc2_mix", "Osc 2 Mix", "Oscillators", "", "Level of the second oscillator.",
     0.0f, 1.0f, 0.5f, 0, S::Live, Y},
    {"synth_osc2_semitones", "Osc 2 Pitch", "Oscillators", "st", "Pitch of the second oscillator.",
     -24.0f, 24.0f, 0.0f, kInt | kBipolar, S::Live, Y},
    {"synth_detune", "Detune", "Oscillators", "ct", "Offset between the two oscillators: slow beating.",
     0.0f, 50.0f, 7.0f, 0, S::Live, Y},
    {"synth_sub", "Sub", "Oscillators", "", "A square wave an octave below.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_noise", "Noise", "Oscillators", "", "White noise, for breath and air.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_unison", "Unison", "Oscillators", "", "Stacked voices per note, spread across the stereo field.",
     1.0f, 5.0f, 1.0f, kInt, S::Live, Y},
    {"synth_spread", "Spread", "Oscillators", "ct", "Detune width of the unison stack.",
     0.0f, 60.0f, 14.0f, 0, S::Live, Y},
    {"synth_cutoff", "Cutoff", "Filter", "Hz", "Filter frequency: lower is darker.",
     40.0f, 16000.0f, 3000.0f, kLog, S::Live, Y},
    {"synth_resonance", "Resonance", "Filter", "", "Emphasis at the cutoff frequency.",
     0.0f, 1.0f, 0.2f, 0, S::Live, Y},
    {"synth_filter_env", "Env Amount", "Filter", "", "How far the filter envelope opens the filter.",
     0.0f, 1.0f, 0.4f, 0, S::Live, Y},
    {"synth_key_track", "Key Track", "Filter", "", "How much the cutoff follows the note played.",
     0.0f, 1.0f, 0.5f, kAdvanced, S::Live, Y},
    {"synth_velocity", "Velocity", "Filter", "", "How much harder playing opens the filter.",
     0.0f, 1.0f, 0.4f, kAdvanced, S::Live, Y},
    {"synth_filter_attack", "Attack", "Filter", "s", "Time for the filter to open.",
     0.001f, 5.0f, 0.01f, kLog | kAdvanced, S::Live, Y},
    {"synth_filter_decay", "Decay", "Filter", "s", "Time for the filter to settle.",
     0.01f, 10.0f, 0.4f, kLog | kAdvanced, S::Live, Y},
    {"synth_filter_sustain", "Sustain", "Filter", "", "Filter opening while a note is held.",
     0.0f, 1.0f, 0.3f, kAdvanced, S::Live, Y},
    {"synth_filter_release", "Release", "Filter", "s", "Time for the filter to close after a note ends.",
     0.01f, 10.0f, 0.3f, kLog | kAdvanced, S::Live, Y},
    {"synth_attack", "Attack", "Envelope", "s", "Time to reach full level.",
     0.001f, 5.0f, 0.01f, kLog, S::Live, Y},
    {"synth_decay", "Decay", "Envelope", "s", "Time to fall to the sustain level.",
     0.01f, 10.0f, 0.3f, kLog, S::Live, Y},
    {"synth_sustain", "Sustain", "Envelope", "", "Level while a note is held.",
     0.0f, 1.0f, 0.8f, 0, S::Live, Y},
    {"synth_release", "Release", "Envelope", "s", "Time to fade after a note ends.",
     0.01f, 10.0f, 0.3f, kLog, S::Live, Y},
    {"synth_lfo_rate", "Rate", "Modulation", "Hz", "Speed of the LFO.",
     0.05f, 12.0f, 5.0f, kLog, S::Live, Y},
    {"synth_vibrato", "Vibrato", "Modulation", "", "LFO to pitch.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_lfo_filter", "Filter", "Modulation", "", "LFO to the filter cutoff.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_tremolo", "Tremolo", "Modulation", "", "LFO to the level.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},

    // ---- Ambience (patch-wide, like Room and Output) -----------------------------------------------
    {"ambience_scene", "Scene", "Ambience", "", "A sound of the surroundings, generated in real time. Plays with no keys held.",
     0.0f, 30.0f, 0.0f, kChoice, S::Live, ALL, kSceneNames},
    {"ambience_level", "Level", "Ambience", "", "Level of the scene.",
     0.0f, 1.0f, 0.5f, 0, S::Live, ALL},
    {"ambience_tone", "Tone", "Ambience", "", "Darker or brighter.",
     -1.0f, 1.0f, 0.0f, kBipolar, S::Live, ALL},
    {"ambience_motion", "Motion", "Ambience", "", "How busy the scene is: heavier rain, stronger gusts, shorter waves.",
     0.0f, 1.0f, 0.5f, 0, S::Live, ALL},

    // ---- Particles ---------------------------------------------------------------------------------
    {"particle_source", "Source", "Particles", "", "What each grain is made of. Live reads the other parts, and plays bells when no other part is on.",
     0.0f, 5.0f, 1.0f, kChoice, S::Live, P, "Sine|Bell|Glass|Reed|Air|Live"},
    {"particle_density", "Density", "Particles", "/s", "Grains per second, per note: from separate glints to a solid texture.",
     1.0f, 200.0f, 30.0f, kLog, S::Live, P},
    {"particle_size", "Size", "Particles", "ms", "Length of each grain.",
     10.0f, 800.0f, 180.0f, kLog, S::Live, P},
    {"particle_spread", "Pitch Spread", "Particles", "ct", "Random pitch of each grain around the note.",
     0.0f, 1200.0f, 12.0f, 0, S::Live, P},
    {"particle_shimmer", "Shimmer", "Particles", "", "Chance of a grain jumping up an octave or two.",
     0.0f, 1.0f, 0.2f, 0, S::Live, P},
    {"particle_scatter", "Scatter", "Particles", "", "Stereo spread of the grains.",
     0.0f, 1.0f, 0.7f, 0, S::Live, P},
    {"particle_bloom", "Bloom", "Particles", "s", "Time for a cloud to reach full level.",
     0.01f, 8.0f, 0.2f, kLog, S::Live, P},
    {"particle_fade", "Fade", "Particles", "s", "Time for a cloud to die away after the key is released.",
     0.05f, 12.0f, 1.5f, kLog, S::Live, P},

    // ---- Organ types and the aliquot string --------------------------------------------------------
    {"organ_type", "Type", "Organ", "",
     "Tonewheels are near-sine and click at the key. Transistor organs are buzzy and instant. Pipes "
     "speak slowly, with a breathy chiff (Key Click sets its level).",
     0.0f, 2.0f, 0.0f, kChoice, S::Live, O, "Tonewheel|Transistor|Pipe"},
    {"aliquot", "Aliquot", "Strings", "",
     "An extra string an octave above each treble note. It is not struck, but rings in sympathy.",
     0.0f, 1.0f, 0.0f, kRebuild | kAdvanced, S::KeyModel, A},

    // ---- Ambience: second scene and surroundings ---------------------------------------------------
    {"ambience_scene2", "Scene 2", "Ambience", "", "A second scene to play with the first.",
     0.0f, 30.0f, 0.0f, kChoice, S::Live, ALL, kSceneNames},
    {"ambience_blend", "Blend", "Ambience", "", "Balance of the two scenes: at the middle, both play in full.",
     0.0f, 1.0f, 0.5f, 0, S::Live, ALL},
    {"ambience_distance", "Distance", "Surroundings", "",
     "Moves the scene away: distant sound is quieter and loses its highs.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"ambience_width", "Width", "Surroundings", "", "How far the scene spreads, from mono to extra wide.",
     0.0f, 1.5f, 1.0f, 0, S::Live, ALL},
    {"ambience_duck", "Duck", "Surroundings", "",
     "Lowers the scene while you play and brings it back in the pauses.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"ambience_evolve", "Evolve", "Surroundings", "", "Lets the level wander slowly, so a long scene never sounds like a loop.",
     0.0f, 1.0f, 0.25f, 0, S::Live, ALL},

    // ---- Scale, soundboard and case ----------------------------------------------------------------
    {"string_length", "String Length", "Scale", "x",
     "Bass and tenor speaking length, on top of Piano Size. Longer strings are less stiff, so their "
     "overtones stay in tune and the bass is rounder. Shorter ones are stiffer and more metallic.",
     0.6f, 1.3f, 1.0f, kRebuild, S::KeyModel, A},
    {"board_size", "Board Size", "Scale", "x",
     "Soundboard area, on top of Piano Size. A larger board has more, lower modes and moves more air "
     "in the bass.",
     0.6f, 1.5f, 1.0f, kRebuild, S::Soundboard, A},
    {"case_size", "Box Size", "Scale", "x",
     "Size of the rim and case, on top of Piano Size. A larger box resonates lower.",
     0.5f, 2.0f, 1.0f, kLog, S::Live, A},
    {"board_power", "Power", "Soundboard", "x",
     "How freely the board moves under the strings. More power is louder and takes energy from the "
     "strings faster, so notes are bigger but shorter: the trade every piano maker has to settle.",
     0.5f, 2.0f, 1.0f, kLog | kRebuild, S::KeyModel, A},
    {"board_fullness", "Fullness", "Soundboard", "",
     "How thick the sound is: more low-mid board modes and more bass radiation, at the expense of the "
     "highs. The balance moves but the overall level stays.",
     0.0f, 1.0f, 0.5f, kRebuild, S::Soundboard, A},
    {"case_level", "Resonance", "Case", "",
     "How strongly the rim and case vibrate with the strings: the weight under the note.",
     0.0f, 1.0f, 0.5f, 0, S::Live, A},
    {"case_ring", "Ring", "Case", "s",
     "How long the case goes on ringing after a note.",
     0.1f, 3.0f, 1.0f, kLog, S::Live, A},
    {"case_wood", "Wood", "Case", "",
     "Soft wood absorbs and sounds dark. Hard maple is stiffer and holds its upper resonances longer.",
     -1.0f, 1.0f, 0.0f, kBipolar, S::Live, A},

    // ---- Synthesizer voice features ----------------------------------------------------------------
    {"synth_pulse_width", "Pulse Width", "Oscillators", "", "Shape of the pulse wave: hollow at the centre, thin and nasal towards the edges.",
     0.05f, 0.95f, 0.5f, 0, S::Live, Y},
    {"synth_sync", "Sync", "Oscillators", "", "Osc 1 restarts with Osc 2. Sweep Osc 1's pitch with Poly Mod for the tearing lead sound.",
     0.0f, 1.0f, 0.0f, kToggle, S::Live, Y},
    {"synth_filter_type", "Type", "Filter", "", "2-pole is open and vocal, 4-pole is smooth and heavy. Band, High and Notch thin the sound out.",
     0.0f, 4.0f, 0.0f, kChoice, S::Live, Y, "2-Pole|4-Pole|Band|High|Notch"},
    {"synth_drive", "Drive", "Filter", "", "Pushes the oscillators into the filter: thicker and more compressed.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_poly_env", "From Env", "Poly Mod", "", "The filter envelope sends this much to the destination, on each note separately.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_poly_osc", "From Osc 2", "Poly Mod", "", "Osc 2 sends this much to the destination at audio rate: bells, clangs and growls.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_poly_dest", "To", "Poly Mod", "", "What Poly Mod moves.",
     0.0f, 2.0f, 0.0f, kChoice, S::Live, Y, "Pitch|Width|Filter"},
    {"synth_voice_mode", "Play", "Voices", "", "Poly plays chords. Mono plays one note. Legato plays one note and restarts it only after a gap.",
     0.0f, 2.0f, 0.0f, kChoice, S::Live, Y, "Poly|Mono|Legato"},
    {"synth_glide", "Glide", "Voices", "s", "Time to slide from the last note to the new one.",
     0.0f, 2.0f, 0.0f, 0, S::Live, Y},
    {"synth_vintage", "Vintage", "Voices", "", "Makes each key a slightly different voice, in tuning, filter and envelope, as on an old analogue synth.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_pan_spread", "Pan Spread", "Voices", "", "Places each new note somewhere else in the stereo field.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},
    {"synth_lfo_shape", "Shape", "Modulation", "", "Shape of the LFO. S&H jumps to a new random value each cycle.",
     0.0f, 4.0f, 0.0f, kChoice, S::Live, Y, "Sin|Tri|Saw|Sq|S&H"},
    {"synth_lfo_delay", "Delay", "Modulation", "s", "Time for the LFO to fade in on each note: vibrato that arrives by itself, with no wheel.",
     0.0f, 3.0f, 0.0f, 0, S::Live, Y},
    {"synth_lfo_pulse", "Pulse Width", "Modulation", "", "LFO to the pulse width: a slow, moving, chorus-like shimmer.",
     0.0f, 1.0f, 0.0f, 0, S::Live, Y},

    // ---- Tempo and the playing tools -----------------------------------------------------------------
    {"tempo", "Tempo", "Tempo", "bpm", "One tempo for the whole patch: arpeggios, loops, and echoes and LFOs that follow it.",
     40.0f, 240.0f, 120.0f, kInt, S::Live, ALL},
    {"arp_on", "Arpeggiator", "Arpeggiator", "", "Plays held notes one at a time, in time.",
     0.0f, 1.0f, 0.0f, kToggle, S::Live, ALL},
    {"arp_mode", "Order", "Arpeggiator", "", "The order the held notes play in.",
     0.0f, 4.0f, 0.0f, kChoice, S::Live, ALL, "Up|Down|Up-Down|Random|Played"},
    {"arp_rate", "Rate", "Arpeggiator", "", "Length of each step.",
     0.0f, 5.0f, 1.0f, kChoice, S::Live, ALL, "1/4|1/8|1/8T|1/16|1/16T|1/32"},
    {"arp_octaves", "Octaves", "Arpeggiator", "", "How many octaves the pattern climbs.",
     1.0f, 4.0f, 1.0f, kInt, S::Live, ALL},
    {"arp_gate", "Gate", "Arpeggiator", "", "How much of each step a note sounds: short and clipped, or joined up.",
     0.1f, 1.0f, 0.5f, 0, S::Live, ALL & ~D},
    {"arp_hold", "Hold", "Arpeggiator", "", "The pattern keeps playing after you let go, until the next chord.",
     0.0f, 1.0f, 0.0f, kToggle, S::Live, ALL},
    {"strum_time", "Strum", "Arpeggiator", "ms", "Spreads a chord out, lowest note played first, like a hand across strings.",
     0.0f, 200.0f, 0.0f, 0, S::Live, ALL},
    {"chord_follow", "Chord Follow", "Arpeggiator", "", "This part plays the root of the chord you hold, down in the bass. Works with the arpeggiator too.",
     0.0f, 3.0f, 0.0f, kChoice, S::Live, ALL, "Off|Root|Root+5|Root+5+8"},
    {"fx_delay_sync", "Echo Sync", "Effects", "", "Sets the echo to the tempo, in place of Echo Time.",
     0.0f, 5.0f, 0.0f, kChoice, S::Live, ALL, "Off|1/4|1/8.|1/8|1/8T|1/16"},
    {"synth_lfo_sync", "Sync", "Modulation", "", "Sets the LFO to the tempo, in place of Rate.",
     0.0f, 5.0f, 0.0f, kChoice, S::Live, Y, "Off|1 Bar|1/2|1/4|1/8|1/16"},

    // ---- Mallets and plucked strings --------------------------------------------------------------
    {"modal_type", "Type", "Mallet", "", "What is being struck. Each has its own tuning of overtones.",
     0.0f, 10.0f, 0.0f, kChoice, S::Live, M,
     "Vibes|Marimba|Xylo|Glock|Celesta|Kalimba|Tubular|Harp|Clav|Dulcimer|Cimbalom"},
    {"modal_hardness", "Hardness", "Mallet", "", "From soft yarn to hard plastic. Harder playing brightens it too.",
     0.0f, 1.0f, 0.5f, 0, S::Live, M},
    {"modal_position", "Position", "Mallet", "", "Where it is struck: the middle of a bar is pure, near the end is rich. On strings, a pluck near the bridge is thin and bright.",
     0.0f, 1.0f, 0.5f, 0, S::Live, M},
    {"modal_decay", "Ring", "Mallet", "x", "How long it rings.",
     0.2f, 4.0f, 1.0f, kLog, S::Live, M},
    {"modal_damping", "Damper", "Mallet", "", "How firmly the damper stops a note, on the instruments that have one.",
     0.0f, 1.0f, 1.0f, 0, S::Live, M},
    {"modal_body", "Resonator", "Mallet", "", "How much the tube or box under it strengthens the fundamental.",
     0.0f, 1.0f, 0.5f, 0, S::Live, M},
    {"modal_noise", "Knock", "Mallet", "", "The sound of the mallet itself.",
     0.0f, 1.0f, 0.15f, 0, S::Live, M},
    {"modal_tremolo", "Motor", "Mallet", "", "The turning discs of a vibraphone: a slow rise and fall.",
     0.0f, 1.0f, 0.0f, 0, S::Live, M},
    {"modal_tremolo_rate", "Motor Speed", "Mallet", "Hz", "How fast the discs turn.",
     1.0f, 12.0f, 5.0f, kLog, S::Live, M},

    // ---- Particles from live sound -------------------------------------------------------------------
    {"particle_freeze", "Freeze", "Particles", "", "With Source on Live: holds the moment, so the cloud stays made of what you just played.",
     0.0f, 1.0f, 0.0f, kToggle, S::Live, P},
    {"particle_region", "Memory", "Particles", "s", "With Source on Live: how far back the grains reach.",
     0.1f, 5.0f, 1.5f, kLog, S::Live, P},

    // ---- Room, master and microphones ----------------------------------------------------------------
    {"reverb_type", "Type", "Room", "", "Room is natural. Plate is dense and smooth, Chamber is small and warm, Spring is boingy and vintage.",
     0.0f, 3.0f, 0.0f, kChoice, S::Live, ALL, "Room|Plate|Chamber|Spring"},
    {"part_reverb_send", "Room Send", "Effects", "x", "How much of this part goes to the room: 0 keeps it dry, as a bass often should be.",
     0.0f, 2.0f, 1.0f, 0, S::Live, ALL},
    {"part_eq_low", "EQ Low", "Effects", "dB", "This part's bass.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, ALL},
    {"part_eq_mid", "EQ Mid", "Effects", "dB", "This part's middle: pull it down to make room for another.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, ALL},
    {"part_eq_high", "EQ High", "Effects", "dB", "This part's treble.",
     -12.0f, 12.0f, 0.0f, kBipolar, S::Live, ALL},
    {"master_comp", "Compressor", "Output", "", "Evens out loud and soft, so a band mix or a small speaker holds together.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"master_tape", "Tape", "Output", "", "Soft saturation and a gentle roll-off of the top, like a warm tape machine.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"mic_distance", "Distance", "Microphones", "", "From close and bright to out in the hall.",
     -1.0f, 1.0f, 0.0f, kBipolar, S::Live, A},
    {"mic_angle", "Angle", "Microphones", "", "Towards the bass side or the treble side.",
     -1.0f, 1.0f, 0.0f, kBipolar, S::Live, A},

    // ---- Ambience: shaping the scene ---------------------------------------------------------------
    {"ambience_detail", "Detail", "Ambience", "", "Balance of the steady bed and the single sounds in it, such as drops, birds and bells.",
     0.0f, 1.0f, 0.5f, 0, S::Live, ALL},
    {"ambience_key", "Key", "Ambience", "", "What Chimes and Temple are tuned to, so they can sit in your song.",
     0.0f, 11.0f, 0.0f, kChoice, S::Live, ALL, "A|A#|B|C|C#|D|D#|E|F|F#|G|G#"},
    {"ambience_low_cut", "Low Cut", "Surroundings", "Hz", "Takes the rumble out of a scene, to keep it off your left hand.",
     20.0f, 800.0f, 20.0f, kLog, S::Live, ALL},
    {"ambience_drift", "Drift", "Surroundings", "", "Moves the scene slowly from side to side.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"ambience_swell", "Swell", "Surroundings", "", "Makes the scene rise and fall like breathing.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},
    {"ambience_swell_time", "Swell Time", "Surroundings", "s", "How long one breath of Swell takes.",
     2.0f, 30.0f, 8.0f, kLog, S::Live, ALL},
    {"ambience_follow", "Follow", "Surroundings", "", "The scene grows while you play and fades when you stop: the opposite of Duck.",
     0.0f, 1.0f, 0.0f, 0, S::Live, ALL},

    // ---- Guitar ------------------------------------------------------------------------------------
    {"guitar_type", "Guitar", "Guitar", "", "The instrument. Cedar tops are warm and quick to speak. Spruce is clearer and carries further. The basses have four strings, a fourth apart.",
     0.0f, 8.0f, 0.0f, kChoice, S::Live, G, "Cedar Classical|Spruce Classical|Double Bass|Electric Bass|Dreadnought|Grand Auditorium|Archtop|Single Coil|Humbucker"},
    {"guitar_position", "Hand", "Guitar", "", "Where the hand plucks: metallic near the bridge, sweet towards the neck.",
     0.0f, 1.0f, 0.45f, 0, S::Live, G},
    {"guitar_touch", "Touch", "Guitar", "", "From the soft flesh of the thumb, with almost no highs, to a sharp nail.",
     0.0f, 1.0f, 0.45f, 0, S::Live, G},
    {"guitar_decay", "Ring", "Guitar", "x", "How long the strings ring.",
     0.4f, 2.5f, 1.0f, kLog, S::Live, G},
    {"guitar_body", "Body", "Guitar Body", "", "How much of the wooden box you hear, against the bare strings.",
     0.0f, 1.0f, 0.8f, 0, S::Live, G},
    {"guitar_resonance", "Resonance", "Guitar Strings", "", "Open strings ringing in sympathy with the notes played.",
     0.0f, 1.0f, 0.1f, 0, S::Live, G},
    {"guitar_noise", "Finger Noise", "Guitar Strings", "", "The sound of the finger on the string.",
     0.0f, 1.0f, 0.07f, 0, S::Live, G},
    {"guitar_mic", "Mic", "Guitar Body", "", "From a hard bridge pickup to a microphone in the room.",
     0.0f, 1.0f, 1.0f, 0, S::Live, G},
    {"guitar_bass_tone", "Bass Tone", "Guitar Strings", "", "How bright the three wound bass strings are when plucked: soft thumb to crisp.",
     0.0f, 1.0f, 0.5f, 0, S::Live, G},
    {"guitar_bass_ring", "Bass Ring", "Guitar Strings", "", "How long the bass strings' upper partials last. Too much sounds like a spring.",
     0.0f, 1.0f, 0.5f, 0, S::Live, G},
    {"guitar_knock", "Knock", "Guitar Body", "", "The knock of the wooden top at each pluck.",
     0.0f, 1.0f, 0.5f, 0, S::Live, G},
    {"guitar_air", "Air", "Guitar Body", "", "The highs radiated by the top: warm and close, or open and clear.",
     0.0f, 1.0f, 0.5f, 0, S::Live, G},
    {"guitar_stretch", "Stretch", "Guitar Strings", "", "How sharp a hard pluck starts before the string settles.",
     0.0f, 1.0f, 0.5f, 0, S::Live, G},
    {"guitar_stop", "Finger Stop", "Guitar Strings", "s", "How quickly a lifted finger stops the note.",
     0.03f, 0.5f, 0.09f, kLog, S::Live, G},

    // ---- Drums ---------------------------------------------------------------------------------
    {"drum_kit", "Kit", "Drums", "", "The drums and how they are played: brushes or sticks on a small jazz kit, or a bigger one.",
     0.0f, 5.0f, 0.0f, kChoice, S::Live, D, "Jazz Brushes|Jazz Sticks|Studio|Rock|Tight Funk|Vintage"},
    {"drum_tune", "Tune", "Drums", "st", "The tension of the heads, and with it the pitch of every drum.",
     -7.0f, 7.0f, 0.0f, 0, S::Live, D},
    {"drum_ring", "Ring", "Drums", "x", "How long the drums and cymbals ring: taped up and dead, or wide open.",
     0.4f, 2.5f, 1.0f, kLog, S::Live, D},
    {"drum_wires", "Snare Wires", "Drums", "", "How tight the wires under the snare are, from a dry knock to a long buzz.",
     0.0f, 1.0f, 0.7f, 0, S::Live, D},
    {"drum_hardness", "Hardness", "Drums", "", "How hard the beater and stick tips are: soft felt and wood, or plastic.",
     0.0f, 1.0f, 0.5f, 0, S::Live, D},
    {"drum_kick_level", "Kick", "Drum Mix", "dB", "The level of the bass drum.",
     -18.0f, 9.0f, 0.0f, 0, S::Live, D},
    {"drum_snare_level", "Snare", "Drum Mix", "dB", "The level of the snare, brushes and side stick.",
     -18.0f, 9.0f, 0.0f, 0, S::Live, D},
    {"drum_cymbal_level", "Cymbals", "Drum Mix", "dB", "The level of the hi-hat, ride and crash.",
     -18.0f, 9.0f, 0.0f, 0, S::Live, D},
    {"drum_width", "Width", "Drum Mix", "", "How far the kit spreads across the stereo image.",
     0.0f, 1.0f, 0.5f, 0, S::Live, D},
    {"guitar_drive", "Drive", "Guitar Body", "", "An amp pushed past clean: warm at first, then crunch.",
     0.0f, 1.0f, 0.0f, 0, S::Live, G},

    // ---- Pitch bend: for controllers with a wheel. A piano and a drum kit do not bend. -------
    {"bend_range", "Bend Range", "Keyboard", "st",
     "How far the pitch wheel bends, up and down, in semitones.",
     0.0f, 12.0f, 2.0f, kInt | kAdvanced, S::Live, E | O | Y | P | M | G},

    // ---- Calibration (acoustic): the constants the model was fitted with -----------------------
    // Each default is the fitted value, exactly, so a patch that leaves them alone sounds as before.
    // Multipliers scale the fitted value of every key; the curves' shapes stay as fitted.
    {"felt_damping", "Felt Damping", "Hammer Physics", "x",
     "Energy the felt absorbs as it is squeezed (hysteresis). More gives a rounder, less ringing blow.",
     0.0f, 6.0f, 1.0f, kRebuild, S::KeyModel, A},
    {"softest_blow", "Softest Blow", "Hammer Physics", "x",
     "Hammer speed of the softest key stroke. Higher makes pianissimo louder and brighter.",
     0.4f, 2.5f, 1.0f, kLog, S::Live, A},
    {"hardest_blow", "Hardest Blow", "Hammer Physics", "x",
     "Hammer speed of the hardest key stroke. Higher makes fortissimo louder and more clangorous.",
     0.5f, 1.5f, 1.0f, 0, S::Live, A},
    {"wave_return", "Wave Return", "Hammer Physics", "x",
     "How much of the string's wave comes back from the agraffe and bridge while the hammer is still on it.",
     0.3f, 1.0f, 1.0f, kRebuild, S::KeyModel, A},
    {"treble_voicing", "Treble Voicing", "Hammer Physics", "x",
     "Corner of the treble's voicing filter (needled hammers, stiff bridge). Higher lets more top through.",
     0.25f, 4.0f, 1.0f, kLog | kRebuild, S::KeyModel, A},
    {"key_trims", "Key Trims", "Hammer Physics", "x",
     "The fitted loudness trims that even out the keys: 0 leaves the raw model, 1 as fitted.",
     0.0f, 1.5f, 1.0f, kRebuild, S::KeyModel, A},
    {"string_tension", "Tension", "String Physics", "x",
     "Tension of every string at the same pitch. Higher is heavier wire: louder, with a quicker prompt decay.",
     0.5f, 2.0f, 1.0f, kLog | kRebuild, S::KeyModel, A},
    {"sideways_coupling", "Sideways Coupling", "String Physics", "x",
     "How much of the bridge loss the sideways vibration sees: less lets the aftersound ring longer.",
     0.5f, 16.0f, 1.0f, kLog | kRebuild, S::KeyModel, A},
    {"sideways_detune", "Sideways Detune", "String Physics", "x",
     "Pitch offset of the sideways vibration, which beats against the main one in the aftersound.",
     0.0f, 10.0f, 1.0f, kRebuild, S::KeyModel, A},
    {"phantom_spread", "Phantom Spread", "String Physics", "x",
     "Share of the phantom partials passed broadband rather than through the longitudinal resonances.",
     0.0f, 6.0f, 1.0f, kRebuild, S::KeyModel, A},
    {"damper_corner", "Damper Corner", "String Physics", "Hz",
     "Below this the dampers stop a partial gently, above it firmly: lower makes releases darker and quicker.",
     40.0f, 4000.0f, 80.0f, kLog | kRebuild, S::KeyModel, A},
    {"bridge_rolloff", "Bridge Roll-off", "Bridge Physics", "Hz",
     "Above this the bridge grows stiffer and takes less energy: high partials ring longer below it.",
     300.0f, 8000.0f, 2500.0f, kLog | kRebuild, S::KeyModel, A},
    {"bass_relief", "Bass Relief", "Bridge Physics", "x",
     "How much less the low bridge drains the 500-1500 Hz partials of A1-C3, the bass's middle.",
     0.0f, 2.0f, 1.0f, kRebuild, S::KeyModel, A},
    {"board_lowest_mode", "Lowest Mode", "Board Physics", "Hz",
     "The soundboard's lowest resonance: where the board stops supporting the bass.",
     20.0f, 80.0f, 38.0f, kLog | kRebuild, S::Soundboard, A},
    {"board_mode_spacing", "Mode Spacing", "Board Physics", "Hz",
     "Average distance between the board's resonances: wider is a sparser, more uneven board.",
     8.0f, 32.0f, 16.0f, kLog | kRebuild, S::Soundboard, A},
    {"board_radiation", "Radiation Corner", "Board Physics", "Hz",
     "Below this the board radiates poorly: higher thins the bass.",
     70.0f, 300.0f, 100.0f, kLog | kRebuild, S::Soundboard, A},
    {"board_high_rolloff", "High Roll-off", "Board Physics", "Hz",
     "Where the board's radiation falls away at the top.",
     2000.0f, 12000.0f, 5500.0f, kLog | kRebuild, S::Soundboard, A},
    {"board_damping_corner", "Damping Corner", "Board Physics", "Hz",
     "Above this the board's resonances die faster: higher keeps the board ringing in the mids.",
     100.0f, 1200.0f, 350.0f, kLog | kRebuild, S::Soundboard, A},
    {"board_low_spread", "Low Spread", "Board Physics", "",
     "Left-right difference of the board's low resonances: wider is a broader bass image.",
     0.0f, 1.0f, 0.5f, kRebuild, S::Soundboard, A},
    {"frame_shake", "Frame Shake", "Board Physics", "x",
     "How hard each strike shakes the case and frame: the thump under the note.",
     0.0f, 10.0f, 1.0f, 0, S::Live, A},
}};
// clang-format on

}  // namespace

const std::array<GroupSpec, kNumGroups>& groupTable() noexcept { return kGroups; }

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
    if (spec.flags & (HK_PARAM_FLAG_INTEGER | HK_PARAM_FLAG_CHOICE | HK_PARAM_FLAG_TOGGLE)) value = std::round(value);

    auto& slot = values_[static_cast<size_t>(id)];
    if (slot.load(std::memory_order_relaxed) == value) return;
    slot.store(value, std::memory_order_relaxed);
    const auto scope = static_cast<uint8_t>(spec.scope);
    if (scope == 0) generations_[0].fetch_add(1, std::memory_order_acq_rel);
    if (scope & static_cast<uint8_t>(ParamScope::KeyModel)) generations_[1].fetch_add(1, std::memory_order_acq_rel);
    if (scope & static_cast<uint8_t>(ParamScope::Soundboard)) generations_[2].fetch_add(1, std::memory_order_acq_rel);
    anyGeneration_.fetch_add(1, std::memory_order_acq_rel);
}

void ParameterStore::copyChangedFrom(const ParameterStore& other) noexcept {
    for (int32_t i = 0; i < kParamCount; ++i) {
        const auto id = static_cast<ParamId>(i);
        const float value = other.get(id);
        if (value != get(id)) set(id, value);
    }
    // The voicing is 1408 values: compared only when the other store's stamp says it changed.
    // The stamp is read first, so a change that lands during the copy leaves the stamps apart and
    // is copied next time.
    const uint64_t stamp = other.voicingStamp_.load(std::memory_order_acquire);
    if (stamp == voicingStamp_.load(std::memory_order_relaxed)) return;
    bool changed = false;
    for (size_t i = 0; i < voicing_.size(); ++i) {
        const float value = other.voicing_[i].load(std::memory_order_relaxed);
        if (value != voicing_[i].load(std::memory_order_relaxed)) {
            voicing_[i].store(value, std::memory_order_relaxed);
            changed = true;
        }
    }
    voicingStamp_.store(stamp, std::memory_order_release);
    if (changed) bumpVoicing();
}

void ParameterStore::setVoicing(VoicingId id, const float* amounts, int32_t count) noexcept {
    if (amounts == nullptr || static_cast<int32_t>(id) < 0 || id >= VoicingId::Count) return;
    bool changed = false;
    for (int32_t k = 0; k < std::min(count, kVoicingKeys); ++k) {
        const float a = std::isfinite(amounts[k]) ? std::clamp(amounts[k], -1.0f, 1.0f) : 0.0f;
        auto& slot = voicing_[voicingSlot(id, k)];
        if (slot.load(std::memory_order_relaxed) != a) {
            slot.store(a, std::memory_order_relaxed);
            changed = true;
        }
    }
    if (!changed) return;
    static std::atomic<uint64_t> nextStamp{1};
    voicingStamp_.store(nextStamp.fetch_add(1, std::memory_order_relaxed), std::memory_order_release);
    bumpVoicing();
}

KeyVoicing ParameterStore::voicingSnapshot() const noexcept {
    KeyVoicing v;
    for (int32_t q = 0; q < kVoicingCount; ++q) {
        for (int32_t k = 0; k < kVoicingKeys; ++k) {
            v.amount[static_cast<size_t>(q)][static_cast<size_t>(k)] = voicing(static_cast<VoicingId>(q), k);
        }
    }
    return v;
}

void ParameterStore::bumpVoicing() noexcept {
    generations_[1].fetch_add(1, std::memory_order_acq_rel);
    anyGeneration_.fetch_add(1, std::memory_order_acq_rel);
}

void ParameterStore::resetToDefaults() noexcept {
    for (int32_t i = 0; i < kParamCount; ++i) {
        set(static_cast<ParamId>(i), kTable[static_cast<size_t>(i)].defaultValue);
    }
    for (auto& a : voicing_) a.store(0.0f, std::memory_order_relaxed);
    voicingStamp_.store(0, std::memory_order_release);
    // Make sure a reset always triggers a rebuild check even if values were equal.
    for (auto& g : generations_) g.fetch_add(1, std::memory_order_acq_rel);
    anyGeneration_.fetch_add(1, std::memory_order_acq_rel);
}

}  // namespace hk

/**
 * @file KeyVoicing.cpp
 * @brief The voicing quantities and how an amount maps to a value.
 */
#include "model/KeyVoicing.h"

#include <algorithm>
#include <cmath>

namespace hk {
namespace {

// Ranges follow what a technician can do to one key and what the knobs already span: the felt
// offsets cover the Hardness and Hardening knobs' own +-0.5 around their centre, the multipliers
// two octaves of change either way where the physics allows it.
constexpr std::array<VoicingSpec, kVoicingCount> kVoicing = {{
    {"level", "Level", "Output", "dB",
     "Loudness of the key, as a voicer evens out a row of notes that jump out or hide.",
     -12.0f, 0.0f, 12.0f, false},
    {"brightness", "Brightness", "Output", "dB/oct",
     "Tilts the key's partials: up for a brighter, more present tone, down for a rounder one.",
     -3.0f, 0.0f, 3.0f, false},
    {"hardness", "Hardness", "Hammer", "",
     "Felt stiffness of this hammer, added to the Hardness knob. Needling softens, lacquer hardens.",
     -0.5f, 0.0f, 0.5f, false},
    {"hardening", "Hardening", "Hammer", "",
     "How much this hammer's felt stiffens when played louder, added to the Hardening knob.",
     -0.5f, 0.0f, 0.5f, false},
    {"hammer_mass", "Mass", "Hammer", "x",
     "Weight of this hammer. Heavier stays longer on the string: rounder and darker.",
     0.5f, 1.0f, 2.0f, true},
    {"strike_point", "Strike Point", "Hammer", "x",
     "Where this hammer meets the string. Moving it changes which partials are excited.",
     0.67f, 1.0f, 1.5f, true},
    {"felt_wear", "Felt Wear", "Hammer", "",
     "How unevenly this hammer meets the strings of the unison, added to the Felt Wear knob: more gives a "
     "livelier aftersound.",
     -0.08f, 0.0f, 0.42f, false},
    {"tuning", "Tuning", "Strings", "ct",
     "Pitch of the key, on top of the temperament and stretch.",
     -50.0f, 0.0f, 50.0f, false},
    {"unison_width", "Unison Width", "Strings", "ct",
     "Mistuning between the strings of this key, added to the Unison Width knob: beating and chorus.",
     -2.0f, 0.0f, 8.0f, false},
    {"inharmonicity", "Inharmonicity", "Strings", "x",
     "Stiffness of this key's strings: stretches the upper partials sharp.",
     0.25f, 1.0f, 4.0f, true},
    {"sustain", "Sustain", "Strings", "x",
     "How long the key rings: divides the string's own losses.",
     0.33f, 1.0f, 3.0f, true},
    {"hf_damping", "HF Damping", "Strings", "x",
     "How fast the upper partials of this key die away compared with the fundamental.",
     0.25f, 1.0f, 4.0f, true},
    {"coupling", "Coupling", "Strings", "x",
     "Energy the bridge takes from this key: more gives a louder attack that dies sooner.",
     0.33f, 1.0f, 3.0f, true},
    {"aftersound", "Aftersound", "Strings", "x",
     "Sideways vibration of the strings, which rings on long after the attack.",
     0.125f, 1.0f, 8.0f, true},
    {"phantom", "Phantom", "Strings", "x",
     "Phantom partials from the string's stretching, the growl of the bass and tenor.",
     0.25f, 1.0f, 4.0f, true},
    {"dampers", "Dampers", "Action", "x",
     "How firmly the damper stops this key when it is released.",
     0.25f, 1.0f, 4.0f, true},
}};

}  // namespace

const std::array<VoicingSpec, kVoicingCount>& voicingTable() noexcept { return kVoicing; }

double voicingValue(VoicingId id, float amount) noexcept {
    const VoicingSpec& s = kVoicing[static_cast<size_t>(id)];
    const double a = std::clamp(static_cast<double>(amount), -1.0, 1.0);
    if (a == 0.0) return s.neutral;
    const double end = a > 0.0 ? s.high : s.low;
    const double t = std::abs(a);
    if (s.log) return s.neutral * std::pow(end / s.neutral, t);
    return s.neutral + t * (end - s.neutral);
}

bool KeyVoicing::neutral() const noexcept {
    for (const auto& row : amount) {
        for (const float a : row) {
            if (a != 0.0f) return false;
        }
    }
    return true;
}

}  // namespace hk

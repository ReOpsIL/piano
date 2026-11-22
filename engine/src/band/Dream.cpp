/**
 * @file Dream.cpp
 * @brief The moods, the plan of a piece, and its sections, chords, loops and held notes.
 */
#include "band/Dream.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <numeric>

#include "dsp/MathUtil.h"
#include "model/Temperament.h"

namespace hk {
namespace {

ReverbSettings room(float size, float decaySec, float damping, float predelayMs, int32_t type) {
    ReverbSettings r;
    r.size = size;
    r.decaySec = decaySec;
    r.damping = damping;
    r.predelayMs = predelayMs;
    r.type = type;
    return r;
}

// Scene numbers of AmbienceScene.h.
constexpr int8_t kNone = 0, kRain = 1, kWind = 2, kOcean = 3, kStream = 7, kFire = 8, kForest = 9, kNight = 10,
                 kCave = 11, kRoofRain = 14, kWaterfall = 15, kBeach = 16, kHarbour = 17, kSnow = 18, kPond = 21,
                 kChimes = 22, kTemple = 23, kUnderwater = 28, kSpace = 29, kJungle = 20;

constexpr std::array<std::string_view, 31> kSceneNames = {
    "no surroundings", "rain", "wind", "the sea", "a quiet room", "vinyl", "a storm", "a stream", "a fire",
    "a forest", "a summer night", "a cave", "the city", "a café", "rain on the roof", "a waterfall",
    "a beach", "a harbour", "a snowstorm", "far thunder", "a jungle", "a pond", "wind chimes", "a temple bell",
    "a train", "a plane", "a clock", "a radio", "under water", "space", "an audience"};

constexpr std::array<int8_t, 7> kIonian = {0, 2, 4, 5, 7, 9, 11};
constexpr std::array<int8_t, 7> kLydian = {0, 2, 4, 6, 7, 9, 11};
constexpr std::array<int8_t, 7> kMixolydian = {0, 2, 4, 5, 7, 9, 10};
constexpr std::array<int8_t, 7> kDorian = {0, 2, 3, 5, 7, 9, 10};
constexpr std::array<int8_t, 7> kAeolian = {0, 2, 3, 5, 7, 8, 10};
constexpr std::array<int8_t, 7> kPhrygian = {0, 1, 3, 5, 7, 8, 10};

// A five-note scale, as the steps a phrase leaves out: the fourth and seventh of a major mode
// (Ionian, Lydian or Mixolydian). A minor one (Dorian or Aeolian) would leave out its second and sixth.
constexpr uint8_t kMajorFive = (1u << 3) | (1u << 6);

// ---- Scales of other traditions, as semitones above home; their tunings are in Temperament.h.
// Ragas (Hindustani thaats and Carnatic melakartas use the same notes).
constexpr std::array<int8_t, 7> kBhairav = {0, 1, 4, 5, 7, 8, 11};   // also Mayamalavagowla
constexpr std::array<int8_t, 7> kTodi = {0, 1, 3, 6, 7, 8, 11};
constexpr std::array<int8_t, 7> kBhairavi = {0, 1, 3, 5, 7, 8, 10};
// Maqamat, in the semitones their quarter tones are tuned from.
constexpr std::array<int8_t, 7> kSaba = {0, 2, 3, 4, 7, 8, 10};      // the second tuned half-flat
constexpr std::array<int8_t, 7> kHijaz = {0, 1, 4, 5, 7, 8, 10};
constexpr std::array<int8_t, 7> kNahawand = {0, 2, 3, 5, 7, 8, 11};
constexpr std::array<int8_t, 7> kSikah = {0, 2, 4, 6, 7, 9, 11};     // tuned 0 150 350 550 700 850 1050
// Pelog on seven pitch classes, tuned in Temperament.h.
constexpr std::array<int8_t, 7> kPelog = {0, 1, 3, 5, 7, 8, 9};

// Steps a phrase leaves out to make the five-note scales of these traditions.
constexpr uint8_t kSkip(int a, int b) { return static_cast<uint8_t>((1u << a) | (1u << b)); }
constexpr uint8_t kDegrees(int a, int b) { return static_cast<uint8_t>((1u << a) | (1u << b)); }

// The seventh step falls a semitone coming down (Rast's B half-flat to B flat, Nahawand's B to B flat).
constexpr std::array<int8_t, 7> kSeventhFalls = {0, 0, 0, 0, 0, 0, -1};

// The cycles of the hand drums, one character a step (see DreamMood::rhythm).
constexpr const char* kKeherwa = "DgTkTkdT";               // dha ge na ti | na ka dhi na
constexpr const char* kTeental = "DddDDddDDttTTddD";       // dha dhin dhin dha, ... ta dhin dhin dha
constexpr const char* kMaqsum = "DT.TD.T.";                // dum tek - tek dum - tek -

/** The room for drone music: a warm hall that lets the drone bloom. */
ReverbSettings droneRoom() { return room(0.75f, 4.0f, 0.55f, 30.0f, 0); }

using R = DreamRole;

const std::array<DreamMood, 36> kMoods = {{
    {"Sleep", "Soft felt piano phrases over a warm pad, in the rain.",
     {{{R::Phrases, {"Felt Piano", "Midnight Felt", "Wool Blanket"}, 0.0f, 4, 0.25f},
       {R::Pad, {"Warm Blanket", "Velvet Pad", "Warm Pad"}, -5.0f, 3, 0.4f},
       {R::Glints, {"Tiny Chimes", "Warm Dust", "Fireflies"}, -15.0f, 5, 0.6f},
       {}}},
     {kIonian, kLydian}, 32.0f, {19.7f, 25.3f, 31.1f}, 40.0f,
     {kRain, kRoofRain, kStream}, 0.22f, room(0.85f, 4.5f, 0.6f, 30.0f, 0), 0.45f},
    {"Drift", "A glass pad circling your head, bells drifting past, and space all round.",
     {{{R::Pad, {"Glass Pad", "Cathedral Pad", "Open Sky"}, -6.0f, 3, 0.9f},
       {R::Glints, {"Moon Glass", "Bell Mist", "Frozen Bells"}, -6.0f, 5, 0.6f},
       {R::Phrases, {"Celesta", "Glass Keys", "Vibes in a Hall"}, -5.0f, 5, 0.4f},
       {R::Drone, {"Dark Matter", "Sub Pad", "Deep Drift"}, -14.0f, 2, 0.0f}}},
     {kLydian, kIonian}, 40.0f, {23.1f, 29.3f, 37.7f}, 24.0f,
     {kSpace, kSpace, kWind}, 0.25f, room(1.0f, 7.0f, 0.45f, 40.0f, 1), 0.5f},
    {"Night", "Vibraphone in a minor mode under a dark pad, with crickets outside.",
     {{{R::Phrases, {"Vibes in a Hall", "Felt Vibes", "Soft Marimba"}, -2.0f, 4, 0.3f},
       {R::Pad, {"Night Air", "Deep Current", "Whisper Field"}, -6.0f, 3, 0.5f},
       {R::Glints, {"Fireflies", "Dust Motes", "Tiny Chimes"}, -8.0f, 5, 0.7f},
       {}}},
     {kDorian, kAeolian}, 28.0f, {17.3f, 22.9f, 29.4f}, 32.0f,
     {kNight, kPond, kForest}, 0.19f, room(0.7f, 3.2f, 0.5f, 25.0f, 0), 0.38f},
    {"Ocean", "Slow swells of pad and a soft piano by the sea.",
     {{{R::Pad, {"Slow Tide", "Deep Current", "Warm Pad"}, -5.0f, 3, 0.5f},
       {R::Phrases, {"Snow Piano", "Ambient Felt", "Long Decay Tine"}, -2.0f, 4, 0.3f},
       {R::Glints, {"Snowfall", "Bell Mist", "Moon Glass"}, -12.0f, 5, 0.7f},
       {}}},
     {kMixolydian, kIonian}, 36.0f, {21.1f, 27.7f, 34.3f}, 36.0f,
     {kOcean, kBeach, kHarbour}, 0.2f, room(0.9f, 5.0f, 0.55f, 35.0f, 0), 0.42f},
    {"Morning", "Marimba and kalimba in the early light, with birds.",
     {{{R::Phrases, {"Soft Marimba", "Kalimba", "Celesta"}, -3.0f, 4, 0.3f},
       {R::Pad, {"Morning Haze", "Silk Strings", "Analog Strings"}, -8.0f, 3, 0.3f},
       {R::Glints, {"Tiny Chimes", "Fireflies", "Prism"}, -12.0f, 5, 0.6f},
       {}}},
     {kIonian, kLydian}, 26.0f, {16.3f, 21.1f, 27.9f}, 30.0f,
     {kForest, kStream, kChimes}, 0.25f, room(0.6f, 2.6f, 0.45f, 20.0f, 0), 0.32f},
    {"Cathedral", "Voices and soft organ in a stone nave, with a bell now and then.",
     {{{R::Pad, {"Hall Choir", "Aah Voices", "Choir Pad"}, -6.0f, 3, 0.2f},
       {R::Drone, {"Soft Pad Drawbars", "Flute 8'", "Sunday Morning"}, -10.0f, 2, 0.0f},
       {R::Phrases, {"Tubular Bells", "Celesta", "Cathedral Grand"}, -8.0f, 4, 0.3f},
       {}}},
     {kAeolian, kDorian}, 36.0f, {24.7f, 31.3f, 38.9f}, 48.0f,
     {kTemple, kNone, kCave}, 0.2f, room(1.0f, 6.0f, 0.5f, 45.0f, 0), 0.5f},
    {"Deep Space", "No melody: slow pads and grains drifting round your head, over a low drone.",
     {{{R::Pad, {"Cathedral Pad", "Dark Matter", "Polar Sweep"}, -6.0f, 3, 0.9f},
       {R::Glints, {"Deep Drift", "Slow Glass Rise", "Solar Wind"}, -8.0f, 4, 0.8f},
       {R::Drone, {"Sub Pad", "Velvet Pad", "Dark Matter"}, -12.0f, 2, 0.3f},
       {}}},
     {kLydian, kDorian}, 60.0f, {23.1f, 29.3f, 37.7f}, 20.0f,
     {kSpace, kUnderwater, kNone}, 0.25f, room(1.0f, 8.0f, 0.4f, 50.0f, 1), 0.55f},
    {"Snowfall", "Music box and celesta in falling snow, over soft strings.",
     {{{R::Phrases, {"Music Box", "Warm Celesta", "Glockenspiel"}, -6.0f, 5, 0.3f},
       {R::Pad, {"Silk Strings", "Velvet Pad", "Morning Haze"}, -7.0f, 3, 0.4f},
       {R::Glints, {"Snowfall", "Frozen Bells", "Ice Cavern"}, -12.0f, 5, 0.6f},
       {}}},
     {kLydian, kIonian}, 34.0f, {18.7f, 24.1f, 30.7f}, 36.0f,
     {kSnow, kWind, kNone}, 0.2f, room(0.8f, 4.0f, 0.55f, 30.0f, 0), 0.4f},
    {"Fireside", "A nylon guitar by the fire, under warm strings and lantern light.",
     {{{R::Phrases, {"Dolce Nylon", "Close Mic Nylon", "Concert Harp"}, -2.0f, 4, 0.25f},
       {R::Pad, {"Cello Section", "Warm Pad", "Warm Blanket"}, -8.0f, 3, 0.3f},
       {R::Glints, {"Candlelight", "Lantern Glow", "Warm Dust"}, -14.0f, 5, 0.5f},
       {}}},
     {kIonian, kMixolydian}, 30.0f, {17.9f, 23.3f, 29.9f}, 40.0f,
     {kFire, kFire, kRoofRain}, 0.24f, room(0.5f, 2.0f, 0.6f, 15.0f, 0), 0.28f},
    {"Lullaby", "A music box and soft felt piano on five notes, low and gentle, for a child falling asleep.",
     {{{R::Phrases, {"Lullaby", "Felt Piano", "Music Box"}, -3.0f, 4, 0.2f},
       {R::Pad, {"Warm Blanket", "Velvet Pad", "Warm Pad"}, -7.0f, 3, 0.3f},
       {R::Glints, {"Soft Chimes", "Tiny Chimes", "Fireflies"}, -15.0f, 5, 0.5f},
       {}}},
     {kIonian, kMixolydian}, 34.0f, {21.7f, 27.1f, 33.7f}, 40.0f,
     {kRain, kRoofRain, kNone}, 0.18f, room(0.6f, 3.0f, 0.6f, 25.0f, 0), 0.38f,
     {kMajorFive, kMajorFive}},
    {"Breathe", "Breathe with the pad: in as it swells for four seconds, out as it falls for six. Six breaths a minute.",
     {{{R::Pad, {"Warm Pad", "Choir Pad", "Velvet Pad"}, -4.0f, 3, 0.0f},
       {R::Phrases, {"Felt Piano", "Ambient Felt", "Soft Marimba"}, -7.0f, 4, 0.2f},
       {R::Drone, {"Sub Pad", "Dark Matter", "Soft Pad Drawbars"}, -14.0f, 2, 0.0f},
       {}}},
     {kIonian, kLydian}, 40.0f, {22.7f, 29.3f, 36.1f}, 40.0f,
     {kNone, kStream, kRain}, 0.15f, room(0.7f, 3.5f, 0.55f, 25.0f, 0), 0.4f,
     {kMajorFive, kMajorFive}, 10.0f, 0.4f},
    {"Meditation", "Bells far apart over a low drone and quiet voices, with long silences, for sitting still.",
     {{{R::Drone, {"Hollow Fifth", "Soft Pad Drawbars", "Sub Pad"}, -10.0f, 2, 0.0f},
       {R::Glints, {"Tubular Bells", "Church Bells", "Glass Harp Piano"}, -10.0f, 4, 0.5f},
       {R::Pad, {"Choir Pad", "Night Air", "Whisper Field"}, -12.0f, 3, 0.3f},
       {}}},
     {kDorian, kMixolydian}, 60.0f, {29.3f, 37.1f, 46.7f}, 60.0f,
     {kTemple, kStream, kNone}, 0.18f, room(0.9f, 6.0f, 0.5f, 40.0f, 0), 0.5f},
    {"Tinnitus Relief", "For ringing ears: running water to blend with the ringing, and soft, unhurried notes on a five-note scale to rest your attention on. Set the volume just below the ringing.",
     {{{R::Phrases, {"Soft Marimba", "Kalimba", "Felt Vibes"}, -4.0f, 4, 0.3f},
       {R::Pad, {"Warm Pad", "Warm Blanket", "Velvet Pad"}, -9.0f, 3, 0.3f},
       {R::Glints, {"Soft Chimes", "Tiny Chimes", "Scattered Bells"}, -12.0f, 5, 0.6f},
       {}}},
     {kIonian, kLydian}, 30.0f, {14.3f, 19.7f, 25.1f}, 40.0f,
     {kStream, kWaterfall, kRain}, 0.4f, room(0.7f, 3.0f, 0.5f, 25.0f, 0), 0.38f,
     {kMajorFive, kMajorFive}},
    {"Tinnitus Sleep", "For ringing ears at night: steady rain and a dark, low pad, with a few soft notes far apart. Set the volume just below the ringing.",
     {{{R::Pad, {"Night Air", "Warm Blanket", "Deep Current"}, -6.0f, 3, 0.3f},
       {R::Phrases, {"Midnight Felt", "Felt Piano", "Wool Blanket"}, -4.0f, 3, 0.2f},
       {R::Drone, {"Sub Pad", "Dark Matter", "Velvet Pad"}, -14.0f, 2, 0.0f},
       {}}},
     {kIonian, kMixolydian}, 44.0f, {23.9f, 31.3f, 39.7f}, 48.0f,
     {kRain, kRoofRain, kOcean}, 0.42f, room(0.8f, 4.5f, 0.65f, 30.0f, 0), 0.42f,
     {kMajorFive, kMajorFive}},
    // ---- Ragas: drone music over a tanpura, in a raga's own intonation. ------------------------
    DreamMood{.name = "Yaman",
              .description = "Raga Yaman, for the evening: phrases over a tanpura drone, bright and calm, with the raised fourth.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Velvet Pad"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Santur", "Bamboo Flute", "Zither"}, -3.0f, 4, 0.3f},
                          {R::Glints, {"Singing Bowl", "Soft Chimes", "Church Bells"}, -14.0f, 5, 0.6f},
                          {}}},
              .modes = {kLydian, kLydian}, .chordSeconds = 60.0f, .loopSeconds = {19.3f, 27.1f, 35.9f}, .orbitSeconds = 50.0f,
              .scenes = {kStream, kNight, kTemple}, .sceneLevel = 0.16f, .room = droneRoom(), .roomMix = 0.4f,
              .temperament = kTemperamentRaga, .still = true, .dwell = kDegrees(2, 6), .grace = 0.3f,
              .tradition = "Hindustani raga"},
    DreamMood{.name = "Bhairav",
              .description = "Raga Bhairav, for dawn: the lowered second and sixth over the drone, solemn and devotional, as the birds wake.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Velvet Pad"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Bamboo Flute", "Santur", "Zither"}, -3.0f, 4, 0.3f},
                          {R::Glints, {"Church Bells", "Singing Bowl", "Soft Chimes"}, -14.0f, 5, 0.5f},
                          {}}},
              .modes = {kBhairav, kBhairav}, .chordSeconds = 60.0f, .loopSeconds = {21.1f, 28.7f, 37.3f}, .orbitSeconds = 55.0f,
              .scenes = {kForest, kTemple, kStream}, .sceneLevel = 0.18f, .room = droneRoom(), .roomMix = 0.4f,
              .temperament = kTemperamentRaga, .still = true, .dwell = kDegrees(1, 5), .grace = 0.3f,
              .tradition = "Hindustani raga"},
    DreamMood{.name = "Todi",
              .description = "Raga Todi, for the morning: three lowered notes and the raised fourth, tender and searching.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Warm Blanket"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Bamboo Flute", "Zither", "Santur"}, -3.0f, 4, 0.3f},
                          {R::Glints, {"Soft Chimes", "Singing Bowl", "Tiny Chimes"}, -14.0f, 5, 0.6f},
                          {}}},
              .modes = {kTodi, kTodi}, .chordSeconds = 60.0f, .loopSeconds = {20.3f, 29.9f, 38.1f}, .orbitSeconds = 50.0f,
              .scenes = {kForest, kStream, kPond}, .sceneLevel = 0.18f, .room = droneRoom(), .roomMix = 0.4f,
              .temperament = kTemperamentRaga, .still = true, .dwell = kDegrees(2, 5), .grace = 0.35f,
              .tradition = "Hindustani raga"},
    DreamMood{.name = "Bhairavi",
              .description = "Raga Bhairavi, often sung last: every note that can be lowered is, gentle and full of longing.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Velvet Pad"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Santur", "Bamboo Flute", "Dolce Nylon"}, -3.0f, 4, 0.3f},
                          {R::Glints, {"Singing Bowl", "Church Bells", "Soft Chimes"}, -14.0f, 5, 0.5f},
                          {}}},
              .modes = {kBhairavi, kBhairavi}, .chordSeconds = 60.0f, .loopSeconds = {18.7f, 26.3f, 34.9f}, .orbitSeconds = 50.0f,
              .scenes = {kStream, kRain, kTemple}, .sceneLevel = 0.16f, .room = droneRoom(), .roomMix = 0.42f,
              .temperament = kTemperamentRaga, .still = true, .dwell = kDegrees(0, 3), .grace = 0.3f,
              .tradition = "Hindustani raga"},
    DreamMood{.name = "Bageshree",
              .description = "Raga Bageshree, for late evening: a minor colour that waits on the fourth, the drone tuned to Ma, the fifth barely touched.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Warm Blanket"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Bamboo Flute", "Santur", "Zither"}, -3.0f, 4, 0.25f},
                          {R::Glints, {"Singing Bowl", "Soft Chimes", "Tiny Chimes"}, -15.0f, 5, 0.6f},
                          {}}},
              .modes = {kDorian, kDorian}, .chordSeconds = 60.0f, .loopSeconds = {22.3f, 30.1f, 39.7f}, .orbitSeconds = 60.0f,
              .scenes = {kNight, kPond, kRain}, .sceneLevel = 0.18f, .room = droneRoom(), .roomMix = 0.42f,
              .skip = {1u << 4, 1u << 4},
              .temperament = kTemperamentRaga, .still = true, .droneStep = 5, .dwell = kDegrees(0, 3), .grace = 0.3f,
              .tradition = "Hindustani raga"},
    DreamMood{.name = "Malkauns",
              .description = "Raga Malkauns, for the depth of the night: five notes, no second and no fifth, the drone tuned to Ma.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Warm Blanket"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Santur", "Bamboo Flute", "Zither"}, -3.0f, 3, 0.25f},
                          {R::Glints, {"Singing Bowl", "Church Bells", "Soft Chimes"}, -15.0f, 4, 0.5f},
                          {}}},
              .modes = {kAeolian, kAeolian}, .chordSeconds = 60.0f, .loopSeconds = {23.9f, 31.7f, 41.3f}, .orbitSeconds = 60.0f,
              .scenes = {kNight, kCave, kRain}, .sceneLevel = 0.2f, .room = droneRoom(), .roomMix = 0.45f,
              .skip = {kSkip(1, 4), kSkip(1, 4)},
              .temperament = kTemperamentRaga, .still = true, .droneStep = 5, .dwell = kDegrees(0, 3), .grace = 0.25f,
              .tradition = "Hindustani raga"},
    DreamMood{.name = "Keherwa Morning",
              .description = "Raga Bilawal, the major scale of the morning, over a tanpura, with hand drums softly keeping keherwa.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Velvet Pad"}, -11.0f, 2, 0.0f},
                          {R::Phrases, {"Santur", "Bamboo Flute", "Zither"}, -3.0f, 4, 0.3f},
                          {R::Rhythm, {"Tabla Tones", "Hand Drums", "Frame Drums"}, -9.0f, 3, 0.0f},
                          {R::Glints, {"Soft Chimes", "Singing Bowl", "Tiny Chimes"}, -15.0f, 5, 0.6f}}},
              .modes = {kIonian, kIonian}, .chordSeconds = 60.0f, .loopSeconds = {17.9f, 25.3f, 33.1f}, .orbitSeconds = 45.0f,
              .scenes = {kForest, kStream, kPond}, .sceneLevel = 0.14f, .room = droneRoom(), .roomMix = 0.36f,
              .temperament = kTemperamentRaga, .still = true, .dwell = kDegrees(0, 4), .grace = 0.25f,
              .rhythm = kKeherwa, .rhythmBpm = 76.0f, .stepsPerBeat = 1,
              .tradition = "Hindustani raga", .cycle = "Keherwa, 8 beats"},
    DreamMood{.name = "Teental Kafi",
              .description = "Raga Kafi, warm and folk-like, with the drums keeping teental, sixteen slow beats.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Warm Blanket"}, -11.0f, 2, 0.0f},
                          {R::Phrases, {"Bamboo Flute", "Santur", "Dolce Nylon"}, -3.0f, 4, 0.3f},
                          {R::Rhythm, {"Tabla Tones", "Hand Drums", "Frame Drums"}, -9.0f, 3, 0.0f},
                          {R::Glints, {"Singing Bowl", "Soft Chimes", "Church Bells"}, -15.0f, 5, 0.5f}}},
              .modes = {kDorian, kDorian}, .chordSeconds = 60.0f, .loopSeconds = {19.9f, 27.7f, 36.7f}, .orbitSeconds = 50.0f,
              .scenes = {kStream, kNight, kRain}, .sceneLevel = 0.15f, .room = droneRoom(), .roomMix = 0.38f,
              .temperament = kTemperamentRaga, .still = true, .dwell = kDegrees(2, 4), .grace = 0.3f,
              .rhythm = kTeental, .rhythmBpm = 66.0f, .stepsPerBeat = 1,
              .tradition = "Hindustani raga", .cycle = "Teental, 16 beats"},
    DreamMood{.name = "Hamsadhwani",
              .description = "Carnatic raga Hamsadhwani: five bright notes, ornamented as a veena would, over the drone.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Velvet Pad"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Zither", "Santur", "Bamboo Flute"}, -3.0f, 4, 0.3f},
                          {R::Glints, {"Soft Chimes", "Church Bells", "Tiny Chimes"}, -15.0f, 5, 0.6f},
                          {}}},
              .modes = {kIonian, kIonian}, .chordSeconds = 60.0f, .loopSeconds = {16.7f, 24.1f, 31.9f}, .orbitSeconds = 45.0f,
              .scenes = {kTemple, kStream, kForest}, .sceneLevel = 0.15f, .room = droneRoom(), .roomMix = 0.36f,
              .skip = {kSkip(3, 5), kSkip(3, 5)},
              .temperament = 6, .still = true, .dwell = kDegrees(0, 4), .grace = 0.45f,
              .tradition = "Carnatic raga"},
    DreamMood{.name = "Kharaharapriya",
              .description = "Carnatic raga Kharaharapriya: the Dorian notes, curved with gamaka, over the drone.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Warm Blanket"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Zither", "Bamboo Flute", "Santur"}, -3.0f, 4, 0.3f},
                          {R::Glints, {"Singing Bowl", "Soft Chimes", "Church Bells"}, -15.0f, 5, 0.5f},
                          {}}},
              .modes = {kDorian, kDorian}, .chordSeconds = 60.0f, .loopSeconds = {20.9f, 28.3f, 37.9f}, .orbitSeconds = 50.0f,
              .scenes = {kTemple, kRain, kStream}, .sceneLevel = 0.15f, .room = droneRoom(), .roomMix = 0.4f,
              .temperament = 6, .still = true, .dwell = kDegrees(2, 4), .grace = 0.45f,
              .tradition = "Carnatic raga"},
    DreamMood{.name = "Mayamalavagowla",
              .description = "Carnatic raga Mayamalavagowla, the first one students learn: the lowered second and sixth, over the drone.",
              .voices = {{{R::Drone, {"Tanpura Drone", "Shruti Box", "Velvet Pad"}, -10.0f, 2, 0.0f},
                          {R::Phrases, {"Santur", "Zither", "Bamboo Flute"}, -3.0f, 4, 0.3f},
                          {R::Glints, {"Church Bells", "Singing Bowl", "Soft Chimes"}, -15.0f, 5, 0.5f},
                          {}}},
              .modes = {kBhairav, kBhairav}, .chordSeconds = 60.0f, .loopSeconds = {18.1f, 25.7f, 34.3f}, .orbitSeconds = 50.0f,
              .scenes = {kTemple, kForest, kStream}, .sceneLevel = 0.15f, .room = droneRoom(), .roomMix = 0.4f,
              .temperament = kTemperamentRaga, .still = true, .dwell = kDegrees(0, 4), .grace = 0.4f,
              .tradition = "Carnatic raga"},

    // ---- Maqamat: quarter tones, a slow drone, oud and zither. ------------------------------------
    DreamMood{.name = "Rast",
              .description = "Maqam Rast in quarter tones: the third and seventh half-flat; coming down, the seventh falls to a full flat.",
              .voices = {{{R::Drone, {"Velvet Pad", "Deep Current", "Tanpura Drone"}, -5.5f, 2, 0.0f},
                          {R::Phrases, {"Oud", "Zither", "Bamboo Flute"}, 0.5f, 4, 0.3f},
                          {R::Glints, {"Soft Chimes", "Singing Bowl", "Tiny Chimes"}, -11.5f, 5, 0.6f},
                          {}}},
              .modes = {kIonian, kIonian}, .chordSeconds = 60.0f, .loopSeconds = {17.3f, 24.7f, 32.9f}, .orbitSeconds = 50.0f,
              .scenes = {kWind, kNight, kStream}, .sceneLevel = 0.15f, .room = droneRoom(), .roomMix = 0.36f,
              .temperament = kTemperamentRast, .still = true, .down = {kSeventhFalls, kSeventhFalls},
              .dwell = kDegrees(0, 4), .grace = 0.2f, .tradition = "Arabic maqam"},
    DreamMood{.name = "Bayati",
              .description = "Maqam Bayati: the half-flat second, warm and of the earth, the maqam of so much folk song.",
              .voices = {{{R::Drone, {"Velvet Pad", "Deep Current", "Tanpura Drone"}, -5.5f, 2, 0.0f},
                          {R::Phrases, {"Oud", "Bamboo Flute", "Zither"}, 0.5f, 4, 0.3f},
                          {R::Glints, {"Singing Bowl", "Soft Chimes", "Tiny Chimes"}, -11.5f, 5, 0.6f},
                          {}}},
              .modes = {kAeolian, kAeolian}, .chordSeconds = 60.0f, .loopSeconds = {19.1f, 26.9f, 35.3f}, .orbitSeconds = 50.0f,
              .scenes = {kWind, kNight, kFire}, .sceneLevel = 0.15f, .room = droneRoom(), .roomMix = 0.38f,
              .temperament = kTemperamentBayati, .still = true, .dwell = kDegrees(0, 3), .grace = 0.2f,
              .tradition = "Arabic maqam"},
    DreamMood{.name = "Saba",
              .description = "Maqam Saba: the half-flat second and the lowered fourth, the maqam of sorrow, played slowly.",
              .voices = {{{R::Drone, {"Deep Current", "Velvet Pad", "Tanpura Drone"}, -5.5f, 2, 0.0f},
                          {R::Phrases, {"Bamboo Flute", "Oud", "Zither"}, 0.5f, 4, 0.25f},
                          {R::Glints, {"Singing Bowl", "Soft Chimes", "Church Bells"}, -12.5f, 5, 0.5f},
                          {}}},
              .modes = {kSaba, kSaba}, .chordSeconds = 60.0f, .loopSeconds = {23.3f, 31.1f, 40.7f}, .orbitSeconds = 60.0f,
              .scenes = {kNight, kWind, kRain}, .sceneLevel = 0.16f, .room = droneRoom(), .roomMix = 0.42f,
              .temperament = kTemperamentBayati, .still = true, .dwell = kDegrees(0, 2), .grace = 0.2f,
              .tradition = "Arabic maqam"},
    DreamMood{.name = "Hijaz",
              .description = "Maqam Hijaz: the wide step from the second to the third, over a slow maqsum on hand drums.",
              .voices = {{{R::Drone, {"Velvet Pad", "Deep Current", "Tanpura Drone"}, -6.5f, 2, 0.0f},
                          {R::Phrases, {"Oud", "Zither", "Bamboo Flute"}, 0.5f, 4, 0.3f},
                          {R::Rhythm, {"Frame Drums", "Hand Drums", "Tabla Tones"}, -5.5f, 3, 0.0f},
                          {R::Glints, {"Soft Chimes", "Tiny Chimes", "Singing Bowl"}, -12.5f, 5, 0.6f}}},
              .modes = {kHijaz, kHijaz}, .chordSeconds = 60.0f, .loopSeconds = {16.9f, 23.9f, 31.3f}, .orbitSeconds = 45.0f,
              .scenes = {kWind, kFire, kNight}, .sceneLevel = 0.14f, .room = droneRoom(), .roomMix = 0.34f,
              .still = true, .dwell = kDegrees(0, 4), .grace = 0.2f,
              .rhythm = kMaqsum, .rhythmBpm = 70.0f, .stepsPerBeat = 2,
              .tradition = "Arabic maqam", .cycle = "Maqsum, 4 beats"},
    DreamMood{.name = "Sikah",
              .description = "Maqam Sikah: it rests on a half-flat note itself, so every step around home is a quarter tone off the piano's.",
              .voices = {{{R::Drone, {"Velvet Pad", "Deep Current", "Tanpura Drone"}, -5.5f, 2, 0.0f},
                          {R::Phrases, {"Zither", "Oud", "Bamboo Flute"}, 0.5f, 4, 0.3f},
                          {R::Glints, {"Singing Bowl", "Soft Chimes", "Tiny Chimes"}, -11.5f, 5, 0.6f},
                          {}}},
              .modes = {kSikah, kSikah}, .chordSeconds = 60.0f, .loopSeconds = {20.1f, 28.9f, 37.1f}, .orbitSeconds = 55.0f,
              .scenes = {kNight, kStream, kWind}, .sceneLevel = 0.15f, .room = droneRoom(), .roomMix = 0.4f,
              .temperament = kTemperamentSikah, .still = true, .dwell = kDegrees(0, 2), .grace = 0.2f,
              .tradition = "Arabic maqam"},
    DreamMood{.name = "Nahawand",
              .description = "Maqam Nahawand: the harmonic minor of Arabic music going up, the natural minor coming down. Tender.",
              .voices = {{{R::Drone, {"Deep Current", "Velvet Pad", "Tanpura Drone"}, -5.5f, 2, 0.0f},
                          {R::Phrases, {"Oud", "Dolce Nylon", "Zither"}, 0.5f, 4, 0.3f},
                          {R::Glints, {"Soft Chimes", "Singing Bowl", "Church Bells"}, -11.5f, 5, 0.5f},
                          {}}},
              .modes = {kNahawand, kNahawand}, .chordSeconds = 60.0f, .loopSeconds = {18.3f, 26.1f, 34.7f}, .orbitSeconds = 50.0f,
              .scenes = {kNight, kRain, kFire}, .sceneLevel = 0.15f, .room = droneRoom(), .roomMix = 0.4f,
              .still = true, .down = {kSeventhFalls, kSeventhFalls}, .dwell = kDegrees(0, 4), .grace = 0.2f,
              .tradition = "Arabic maqam"},

    // ---- Gamelan, Japan and the Celtic north. -----------------------------------------------------
    DreamMood{.name = "Slendro",
              .description = "Gamelan in slendro: five nearly equal steps on bronze keys, and a great gong now and then.",
              .voices = {{{R::Phrases, {"Gamelan Saron", "Gamelan Bonang", "Balafon"}, 0.5f, 4, 0.3f},
                          {R::Glints, {"Gong Ageng", "Gamelan Bonang", "Singing Bowl"}, -2.5f, 2, 0.2f},
                          {R::Drone, {"Velvet Pad", "Dark Matter", "Warm Pad"}, -10.5f, 2, 0.0f},
                          {}}},
              .modes = {kIonian, kIonian}, .chordSeconds = 60.0f, .loopSeconds = {12.7f, 17.3f, 23.9f}, .orbitSeconds = 40.0f,
              .scenes = {kJungle, kRain, kPond}, .sceneLevel = 0.16f, .room = room(0.6f, 2.8f, 0.5f, 20.0f, 0), .roomMix = 0.32f,
              .skip = {kSkip(2, 6), kSkip(2, 6)},
              .temperament = kTemperamentSlendro, .still = true, .dwell = kDegrees(0, 3),
              .tradition = "Gamelan"},
    DreamMood{.name = "Pelog",
              .description = "Gamelan in pelog: unequal steps between bronze keys, with gongs, as in Java.",
              .voices = {{{R::Phrases, {"Gamelan Bonang", "Gamelan Saron", "Balafon"}, 0.5f, 4, 0.3f},
                          {R::Glints, {"Gong Ageng", "Singing Bowl", "Gamelan Saron"}, -2.5f, 2, 0.2f},
                          {R::Drone, {"Dark Matter", "Velvet Pad", "Warm Pad"}, -10.5f, 2, 0.0f},
                          {}}},
              .modes = {kPelog, kPelog}, .chordSeconds = 60.0f, .loopSeconds = {13.9f, 18.7f, 25.3f}, .orbitSeconds = 40.0f,
              .scenes = {kJungle, kRain, kNight}, .sceneLevel = 0.16f, .room = room(0.6f, 2.8f, 0.5f, 20.0f, 0), .roomMix = 0.32f,
              .skip = {kSkip(3, 6), kSkip(3, 6)},
              .temperament = kTemperamentPelog, .still = true, .dwell = kDegrees(0, 4),
              .tradition = "Gamelan"},
    DreamMood{.name = "Hirajoshi",
              .description = "The hirajoshi scale on koto, over a quiet drone, in a garden by the water.",
              .voices = {{{R::Phrases, {"Koto", "Concert Harp", "Bamboo Flute"}, 0.5f, 4, 0.3f},
                          {R::Drone, {"Warm Blanket", "Whisper Field", "Velvet Pad"}, -8.5f, 2, 0.0f},
                          {R::Glints, {"Singing Bowl", "Soft Chimes", "Tiny Chimes"}, -11.5f, 5, 0.6f},
                          {}}},
              .modes = {kAeolian, kAeolian}, .chordSeconds = 60.0f, .loopSeconds = {19.7f, 27.3f, 36.3f}, .orbitSeconds = 55.0f,
              .scenes = {kPond, kStream, kRain}, .sceneLevel = 0.2f, .room = room(0.65f, 3.2f, 0.55f, 25.0f, 0), .roomMix = 0.36f,
              .skip = {kSkip(3, 6), kSkip(3, 6)},
              .still = true, .dwell = kDegrees(0, 4), .grace = 0.15f, .tradition = "Japanese"},
    DreamMood{.name = "Miyako-bushi",
              .description = "The in scale of the koto, with its two half steps, by a temple at night.",
              .voices = {{{R::Phrases, {"Koto", "Bamboo Flute", "Concert Harp"}, 0.5f, 4, 0.3f},
                          {R::Drone, {"Whisper Field", "Warm Blanket", "Velvet Pad"}, -8.5f, 2, 0.0f},
                          {R::Glints, {"Church Bells", "Singing Bowl", "Soft Chimes"}, -11.5f, 5, 0.5f},
                          {}}},
              .modes = {kPhrygian, kPhrygian}, .chordSeconds = 60.0f, .loopSeconds = {21.7f, 29.3f, 38.9f}, .orbitSeconds = 55.0f,
              .scenes = {kTemple, kNight, kRain}, .sceneLevel = 0.2f, .room = room(0.7f, 3.6f, 0.55f, 25.0f, 0), .roomMix = 0.4f,
              .skip = {kSkip(2, 6), kSkip(2, 6)},
              .still = true, .dwell = kDegrees(0, 3), .grace = 0.15f, .tradition = "Japanese"},
    DreamMood{.name = "Highland",
              .description = "Mixolydian and Dorian airs on harp over a drone like the pipes', in the wind.",
              .voices = {{{R::Phrases, {"Concert Harp", "Dolce Nylon", "Bamboo Flute"}, 0.5f, 4, 0.3f},
                          {R::Drone, {"Shruti Box", "Velvet Pad", "Tanpura Drone"}, -5.5f, 2, 0.0f},
                          {R::Glints, {"Soft Chimes", "Church Bells", "Tiny Chimes"}, -11.5f, 5, 0.6f},
                          {}}},
              .modes = {kMixolydian, kDorian}, .chordSeconds = 60.0f, .loopSeconds = {17.1f, 24.3f, 32.3f}, .orbitSeconds = 50.0f,
              .scenes = {kWind, kRain, kFire}, .sceneLevel = 0.18f, .room = room(0.7f, 3.5f, 0.55f, 25.0f, 0), .roomMix = 0.38f,
              .temperament = 6, .still = true, .dwell = kDegrees(0, 4), .grace = 0.2f, .tradition = "Celtic"},
}};

constexpr int32_t kHomeAfter = 3;          ///< Chords away from home before it goes back.
constexpr double kPadOverlap = 1.2;        ///< Seconds the old chord is held into the new one.
constexpr int32_t kHighestDegree = 9;      ///< Phrases reach a third above their octave.
constexpr double kEnergySeconds = 45.0;    ///< How long a section's energy takes to arrive.

/** Mixes a seed, so neighbouring seeds start far apart (xorshift must not start at zero). */
uint32_t mix(uint32_t seed) noexcept {
    uint32_t x = seed * 0x9E3779B1u + 0x7F4A7C15u;
    x ^= x >> 16;
    x *= 0x85EBCA6Bu;
    x ^= x >> 13;
    x *= 0xC2B2AE35u;
    x ^= x >> 16;
    return x != 0 ? x : 1u;
}

/** True if a degree's triad has a perfect fifth, so a pad can rest on it. */
bool restsOn(const std::array<int8_t, 7>& mode, int32_t degree) noexcept {
    return (mode[static_cast<size_t>((degree + 4) % 7)] - mode[static_cast<size_t>(degree)] + 12) % 12 == 7;
}

// The scales a player may choose in place of a mood's modes. Five- and six-note scales are seven
// steps with the rest left out of the phrases; the whole-tone and blues scales' seventh step is
// their octave.
const std::array<DreamScale, 21> kScales = {{
    {"Mood's own", "", {}, 0},
    {"Major", "Major and its modes", {0, 2, 4, 5, 7, 9, 11}, 0},
    {"Dorian", "Major and its modes", {0, 2, 3, 5, 7, 9, 10}, 0},
    {"Phrygian", "Major and its modes", {0, 1, 3, 5, 7, 8, 10}, 0},
    {"Lydian", "Major and its modes", {0, 2, 4, 6, 7, 9, 11}, 0},
    {"Mixolydian", "Major and its modes", {0, 2, 4, 5, 7, 9, 10}, 0},
    {"Natural minor", "Major and its modes", {0, 2, 3, 5, 7, 8, 10}, 0},
    {"Locrian", "Major and its modes", {0, 1, 3, 5, 6, 8, 10}, 0},
    {"Harmonic minor", "Minor", {0, 2, 3, 5, 7, 8, 11}, 0},
    {"Melodic minor", "Minor", {0, 2, 3, 5, 7, 9, 11}, 0},
    {"Major pentatonic", "Pentatonic and blues", {0, 2, 4, 5, 7, 9, 11}, (1u << 3) | (1u << 6)},
    {"Minor pentatonic", "Pentatonic and blues", {0, 2, 3, 5, 7, 8, 10}, (1u << 1) | (1u << 5)},
    // Six notes and the octave, so the chords built on every other step rest on a fifth (C sus4,
    // not the C diminished the flat fifth would make), and the phrases play the blues notes alone.
    {"Blues", "Pentatonic and blues", {0, 3, 5, 6, 7, 10, 12}, 0},
    {"Lydian dominant", "Jazz", {0, 2, 4, 6, 7, 9, 10}, 0},
    {"Altered", "Jazz", {0, 1, 3, 4, 6, 8, 10}, 0},
    {"Phrygian dominant", "Jazz", {0, 1, 4, 5, 7, 8, 10}, 0},
    {"Dorian flat 2", "Jazz", {0, 1, 3, 5, 7, 9, 10}, 0},
    {"Lydian augmented", "Jazz", {0, 2, 4, 6, 8, 9, 11}, 0},
    {"Locrian natural 2", "Jazz", {0, 2, 3, 5, 6, 8, 10}, 0},
    {"Mixolydian flat 6", "Jazz", {0, 2, 4, 5, 7, 8, 10}, 0},
    {"Whole tone", "Jazz", {0, 2, 4, 6, 8, 10, 12}, 0},
}};

}  // namespace

std::span<const DreamMood> dreamMoods() noexcept { return kMoods; }

std::span<const DreamScale> dreamScales() noexcept { return kScales; }

int32_t dreamRightNote(int32_t midi, uint32_t scale, uint32_t chord) noexcept {
    const auto in = [](uint32_t set, int32_t m) { return (set >> (((m % 12) + 12) % 12) & 1u) != 0; };
    if (scale == 0 || in(scale, midi)) return midi;
    for (int32_t away = 1; away < 12; ++away) {
        const bool up = in(scale, midi + away), down = in(scale, midi - away);
        if (up && down) return in(chord, midi - away) && !in(chord, midi + away) ? midi - away : midi + away;
        if (up) return midi + away;
        if (down) return midi - away;
    }
    return midi;
}

std::string_view dreamSceneName(int32_t scene) noexcept {
    return scene >= 0 && scene < static_cast<int32_t>(kSceneNames.size()) ? kSceneNames[static_cast<size_t>(scene)] : "";
}

DreamPlan dreamPlan(int32_t mood, uint32_t seed) noexcept {
    const DreamMood& m = kMoods[static_cast<size_t>(std::clamp(mood, 0, static_cast<int32_t>(kMoods.size()) - 1))];
    // Its own stream, apart from the one the piece plays from.
    uint32_t r = mix(seed ^ 0xD1B54A35u);
    const auto next = [&r]() {
        r ^= r << 13;
        r ^= r >> 17;
        r ^= r << 5;
        return static_cast<float>(r & 0xFFFFu) / 65536.0f;
    };
    DreamPlan plan;
    for (size_t v = 0; v < m.voices.size(); ++v) {
        const DreamVoice& voice = m.voices[v];
        int32_t count = 0;
        while (count < 3 && voice.sounds[static_cast<size_t>(count)] != nullptr) ++count;
        plan.sound[v] = voice.role == DreamRole::None || count == 0
                            ? int8_t{-1}
                            : static_cast<int8_t>(static_cast<int32_t>(next() * static_cast<float>(count)));
    }
    plan.mode = next() < 0.5f ? 0 : 1;
    plan.scene = m.scenes[static_cast<size_t>(next() * 3.0f)];
    // Each loop a little longer or shorter, in tenths of a second, never falling into step with
    // another within an hour.
    std::array<int64_t, 3> tenths{};
    for (size_t i = 0; i < tenths.size(); ++i) {
        tenths[i] = std::lround(m.loopSeconds[i] * 10.0f * (0.85f + 0.3f * next()));
        for (bool clash = true; clash;) {
            clash = false;
            for (size_t j = 0; j < i; ++j) clash = clash || std::lcm(tenths[i], tenths[j]) <= 36000;
            if (clash) ++tenths[i];
        }
        plan.loopSeconds[i] = static_cast<float>(tenths[i]) / 10.0f;
    }
    plan.chordSeconds = m.chordSeconds * (0.8f + 0.4f * next());
    return plan;
}

const char* dreamSound(int32_t mood, const DreamPlan& plan, int32_t voice) noexcept {
    if (voice < 0 || voice >= Dream::kVoices || plan.sound[static_cast<size_t>(voice)] < 0) return nullptr;
    const DreamMood& m = kMoods[static_cast<size_t>(std::clamp(mood, 0, static_cast<int32_t>(kMoods.size()) - 1))];
    return m.voices[static_cast<size_t>(voice)].sounds[static_cast<size_t>(plan.sound[static_cast<size_t>(voice)])];
}

const DreamMood& Dream::moodInfo() const noexcept { return kMoods[static_cast<size_t>(mood_)]; }

uint32_t Dream::random() noexcept {
    random_ ^= random_ << 13;
    random_ ^= random_ >> 17;
    random_ ^= random_ << 5;
    return random_;
}

void Dream::start(double now, int32_t mood, uint32_t seed, const DreamSettings& settings) noexcept {
    mood_ = std::clamp(mood, 0, static_cast<int32_t>(kMoods.size()) - 1);
    settings_ = settings;
    key_ = std::clamp(settings.key, 0, 11);  // home from the first block, before the first chord
    scale_ = std::clamp(settings.scale, 0, static_cast<int32_t>(kScales.size()) - 1);
    nextStroke_ = now + 8.0;  // the drums come in after the drone
    strokeIndex_ = 0;
    plan_ = dreamPlan(mood_, seed);
    random_ = mix(seed);
    playing_ = true;
    ending_ = false;
    origin_ = now_ = now;
    degree_ = -1;
    awayFromHome_ = 0;
    chordEnds_ = now + 0.5;  // the pad comes in first
    padClasses_ = 0;
    for (auto& notes : held_) notes.fill(-1);
    droneKey_ = -1;
    eventCount_ = 0;
    played_.fill({});
    playedNext_ = 0;
    nextDegree_ = 0;
    sections_ = 0;
    energy_ = 0.2f;  // it comes in quietly, whatever the section asks for
    energyTarget_ = 0.4f;
    wander_ = 0;
    room_ = 1.0f;
    phraseCount_ = 0;
    followAt_ = -1.0;
    beginSection(now);
    for (int32_t i = 0; i < kLoops; ++i) {
        Loop& loop = loops_[static_cast<size_t>(i)];
        loop.length = plan_.loopSeconds[static_cast<size_t>(i)];
        loop.start = now + 2.5 + i * (4.0 + 3.0 * uniform());
        loop.cursor = 0;
        loop.echoCount = 0;
        writePhrase(loop);
        roll(loop);
    }
    nextGlint_ = now + 6.0 + 6.0 * uniform();
    nextGlintStep_ = 2 * static_cast<int32_t>(uniform() * 2.99f);
}

void Dream::end(double seconds) noexcept {
    if (!playing_) return;
    const double length = std::max(seconds, 0.05);
    // Never later than an ending already under way.
    if (ending_ && now_ + length >= endAt_) return;
    ending_ = true;
    endAt_ = now_ + length;
    endLength_ = length;
}

void Dream::stop(Sink& sink) noexcept {
    for (int32_t voice = 0; voice < kVoices; ++voice) {
        for (int32_t midi = 0; midi < kNotes; ++midi) {
            uint32_t& owner = owner_[static_cast<size_t>(voice)][static_cast<size_t>(midi)];
            if (owner != 0) sink.noteOff(voice, midi);
            owner = 0;
        }
    }
    eventCount_ = 0;
    playing_ = false;
    ending_ = false;
}

float Dream::level() const noexcept {
    if (!playing_ || !ending_) return 1.0f;
    const auto left = static_cast<float>(std::clamp((endAt_ - now_) / endLength_, 0.0, 1.0));
    return left * left;
}

float Dream::energy() const noexcept {
    return std::clamp(settings_.density + (energy_ - 0.5f) * 0.8f, 0.0f, 1.0f);
}

float Dream::pan(int32_t voice) const noexcept {
    if (!playing_ || voice < 0 || voice >= kVoices) return 0.0f;
    const DreamMood& mood = moodInfo();
    const float orbit = mood.voices[static_cast<size_t>(voice)].orbit;
    if (orbit <= 0.0f || mood.orbitSeconds <= 0.0f) return 0.0f;
    // A quarter turn apart, so the voices are never all on one side.
    const double phase = kTwoPi * (now_ - origin_) / mood.orbitSeconds + voice * kTwoPi / 4.0;
    return orbit * static_cast<float>(std::sin(phase));
}

bool Dream::chord(uint32_t& notes, int32_t& root) const noexcept {
    if (!playing_ || degree_ < 0) return false;
    chordOf(key_, degree_, notes, root);
    return true;
}

void Dream::chordOf(int32_t key, int32_t degree, uint32_t& notes, int32_t& root) const noexcept {
    const DreamMood& mood = moodInfo();
    if (mood.still) {
        // Drone music has no chords: home and its drone note.
        notes = (1u << key) | (1u << ((key + mood.droneStep) % 12));
        root = key;
        return;
    }
    const auto& mode = steps();
    notes = 0;
    for (int32_t step = 0; step <= 4; step += 2) {
        notes |= 1u << ((key + mode[static_cast<size_t>((degree + step) % 7)]) % 12);
    }
    root = (key + mode[static_cast<size_t>(degree)]) % 12;
}

uint32_t Dream::scale() const noexcept {
    if (!playing_) return 0;
    uint32_t notes = 0;
    const auto& mode = steps();
    for (size_t i = 0; i < mode.size(); ++i) {
        notes |= 1u << ((key_ + mode[i]) % 12);
        // A note a phrase turns into coming down is the scale's too.
        if (scale_ == 0) {
            const int32_t down = moodInfo().down[static_cast<size_t>(plan_.mode)][i];
            if (down != 0) notes |= 1u << ((key_ + mode[i] + down + 12) % 12);
        }
    }
    return notes;
}

const std::array<int8_t, 7>& Dream::steps() const noexcept {
    return scale_ > 0 ? kScales[static_cast<size_t>(scale_)].steps : moodInfo().modes[static_cast<size_t>(plan_.mode)];
}

uint8_t Dream::skipSteps() const noexcept {
    return scale_ > 0 ? kScales[static_cast<size_t>(scale_)].skip : moodInfo().skip[static_cast<size_t>(plan_.mode)];
}

AmbienceSettings Dream::ambience() const noexcept {
    AmbienceSettings s;
    if (!playing_) return s;
    s.scene = plan_.scene;
    s.level = moodInfo().sceneLevel * std::sqrt(level());
    s.tone = -0.2f;
    s.motion = 0.2f + 0.4f * energy();  // busier rain, more birds, in the fuller sections
    s.distance = 0.4f;
    s.evolve = 0.4f;
    s.lowCutHz = 120.0f;
    s.key = (key_ + 3) % 12;  // tuned scenes count from A
    return s;
}

void Dream::tick(double now, const DreamSettings& settings, Sink& sink) noexcept {
    if (!playing_) return;
    const double dt = std::max(now - now_, 0.0);
    now_ = now;
    settings_ = settings;

    // A timer ends inside the time asked for, with a long fade.
    if (settings.minutes > 0.0f && !ending_) {
        const double total = static_cast<double>(settings.minutes) * 60.0;
        const double fade = std::min(kTimerFadeSeconds, 0.5 * total);
        if (now - origin_ >= total - fade) end(origin_ + total - now);
    }
    if (ending_ && now >= endAt_) {
        stop(sink);
        return;
    }

    if (now >= sectionEnds_) beginSection(now);
    energy_ += (energyTarget_ - energy_) * static_cast<float>(1.0 - std::exp(-dt / kEnergySeconds));

    const DreamMood& mood = moodInfo();
    const double horizon = now + kLookahead;
    listen(now, dt, horizon);
    while (chordEnds_ <= horizon) changeChord(chordEnds_);

    const float e = energy();
    for (int32_t voice = 0; voice < kVoices; ++voice) {
        const DreamRole role = mood.voices[static_cast<size_t>(voice)].role;
        if (role == DreamRole::Phrases) {
            for (int32_t index = 0; index < kLoops; ++index) {
                Loop& loop = loops_[static_cast<size_t>(index)];
                // Each note is worked out as it comes due, so it is in the key and over the chord of
                // that moment, not of when the loop came round.
                for (;;) {
                    if (loop.cursor >= loop.count) nextRound(loop);
                    const PhraseNote& n = loop.notes[static_cast<size_t>(loop.cursor)];
                    const double at = loop.start + static_cast<double>(n.offset);
                    if (at > horizon) break;
                    // The player's phrase comes back even in a section that rests.
                    if ((!resting_ || n.yours) && loop.plays[static_cast<size_t>(loop.cursor)]) playNote(voice, loop, loop.cursor, at);
                    ++loop.cursor;
                }
            }
        } else if (role == DreamRole::Glints) {
            while (nextGlint_ <= horizon) {
                glint(voice, nextGlint_);
                nextGlint_ += (16.0 - 9.0 * static_cast<double>(e)) * (0.6 + 0.8 * uniform());
            }
        } else if (role == DreamRole::Rhythm && mood.rhythm != nullptr && mood.rhythmBpm > 0.0f) {
            const double step = 60.0 / (static_cast<double>(mood.rhythmBpm) * std::max<int32_t>(mood.stepsPerBeat, 1));
            while (nextStroke_ <= horizon) {
                stroke(voice, nextStroke_);
                nextStroke_ += step;
            }
        }
    }
    fire(now, sink);
}

uint32_t Dream::push(const Event& event) noexcept {
    if (eventCount_ >= kMaxEvents) return 0;
    events_[static_cast<size_t>(eventCount_++)] = event;
    return event.id;
}

uint32_t Dream::note(int32_t voice, int32_t midi, float velocity, double at, double length, bool yours) noexcept {
    if (midi < 0 || midi >= kNotes || eventCount_ + 2 > kMaxEvents) return 0;
    const uint32_t id = nextId_++;
    push({at, id, std::clamp(velocity, 0.05f, 1.0f), static_cast<float>(length), static_cast<int16_t>(midi),
          static_cast<uint8_t>(voice), EventKind::On, yours});
    if (length > 0.0) push({at + length, id, 0.0f, 0.0f, static_cast<int16_t>(midi), static_cast<uint8_t>(voice), EventKind::Off});
    return id;
}

void Dream::release(int32_t voice, int32_t midi, uint32_t id, double at) noexcept {
    push({at, id, 0.0f, 0.0f, static_cast<int16_t>(midi), static_cast<uint8_t>(voice), EventKind::Off});
}

void Dream::fire(double now, Sink& sink) noexcept {
    int32_t kept = 0;
    for (int32_t i = 0; i < eventCount_; ++i) {
        const Event& event = events_[static_cast<size_t>(i)];
        if (event.at > now) {
            if (kept != i) events_[static_cast<size_t>(kept)] = event;
            ++kept;
            continue;
        }
        auto& owners = owner_[event.voice];
        const auto midi = static_cast<size_t>(event.midi);
        if (event.kind == EventKind::On) {
            if (owners[midi] != 0) sink.noteOff(event.voice, event.midi);
            sink.noteOn(event.voice, event.midi, event.velocity);
            owners[midi] = event.id;
            if (event.length > 0.0f) {
                played_[static_cast<size_t>(playedNext_)] = {event.at - origin_, event.length, event.midi, event.voice, event.yours};
                playedNext_ = (playedNext_ + 1) % static_cast<int32_t>(played_.size());
            }
        } else if (owners[midi] == event.id) {
            sink.noteOff(event.voice, event.midi);
            owners[midi] = 0;
        }
    }
    eventCount_ = kept;
}

void Dream::dropPending(double from) noexcept {
    const DreamMood& mood = moodInfo();
    int32_t kept = 0;
    for (int32_t i = 0; i < eventCount_; ++i) {
        const Event& event = events_[static_cast<size_t>(i)];
        const DreamRole role = mood.voices[event.voice].role;
        // An Off left behind finds no note of its own, and does nothing.
        const bool drop = event.kind == EventKind::On && event.at >= from &&
                          (role == DreamRole::Phrases || role == DreamRole::Glints);
        if (drop) continue;
        if (kept != i) events_[static_cast<size_t>(kept)] = event;
        ++kept;
    }
    eventCount_ = kept;
}

int32_t Dream::pitch(int32_t octave, int32_t degree) const noexcept {
    const auto& mode = steps();
    // Home stays within a tritone of C, so a key never moves a voice out of its register.
    const int32_t home = 12 * (octave + 1) + (key_ <= 6 ? key_ : key_ - 12);
    const int32_t octaves = degree >= 0 ? degree / 7 : (degree - 6) / 7;
    const int32_t step = degree - 7 * octaves;
    return home + 12 * octaves + mode[static_cast<size_t>(step)];
}

int32_t Dream::phraseDegree(int32_t degree, bool yours) const noexcept {
    const uint8_t skip = skipSteps();
    if (skip == 0 || yours) return degree;
    const int32_t step = ((degree % 7) + 7) % 7;
    return (skip >> step & 1u) != 0 ? degree + 1 : degree;
}

int32_t Dream::avoidClash(int32_t midi) const noexcept {
    // A note a semitone from one the pad holds rubs for as long as both ring: take the pad's note.
    const int32_t pc = ((midi % 12) + 12) % 12;
    if (padClasses_ == 0 || (padClasses_ >> pc & 1u) != 0) return midi;
    if ((padClasses_ >> ((pc + 11) % 12) & 1u) != 0) return midi - 1;
    if ((padClasses_ >> ((pc + 1) % 12) & 1u) != 0) return midi + 1;
    return midi;
}

void Dream::beginSection(double at) noexcept {
    ++sections_;
    sectionEnds_ = at + 150.0 + 180.0 * uniform();
    // Somewhere else: a section is heard as a change only if it is one.
    float target = uniform();
    for (int32_t tries = 0; tries < 4 && std::abs(target - energyTarget_) < 0.25f; ++tries) target = uniform();
    energyTarget_ = target;
    const bool later = sections_ > 1;
    resting_ = later && uniform() < 0.18f;
    lift_ = later && !resting_ && uniform() < 0.2f ? 1 : 0;
    // After a while, home moves to a neighbour a fifth away, and comes back.
    if (sections_ > 2 && !moodInfo().still) {
        if (wander_ == 0 && uniform() < 0.3f) {
            wander_ = uniform() < 0.5f ? 7 : 5;
        } else if (wander_ != 0 && uniform() < 0.6f) {
            wander_ = 0;
        }
    }
}

void Dream::changeChord(double at) noexcept {
    // A new key, asked for or wandered to, waits for a new chord, so it arrives as a change of
    // harmony rather than a jolt, and starts from home.
    const int32_t wantedKey = (std::clamp(settings_.key, 0, 11) + wander_) % 12;
    const int32_t wantedScale = std::clamp(settings_.scale, 0, static_cast<int32_t>(kScales.size()) - 1);
    bool newKey = false;
    if (degree_ < 0) {
        key_ = wantedKey;
        scale_ = wantedScale;
    } else if (wantedKey != key_ || wantedScale != scale_) {
        key_ = wantedKey;
        scale_ = wantedScale;
        newKey = true;
        dropPending(now_);
    }

    const int32_t next = degree_ < 0 || newKey ? 0 : nextDegree_;
    awayFromHome_ = next == 0 ? 0 : awayFromHome_ + 1;
    degree_ = next;
    chordStarted_ = at;
    chordEnds_ = at + static_cast<double>(plan_.chordSeconds) * (0.7 + 0.6 * uniform());
    nextDegree_ = pickChord(degree_);

    const DreamMood& mood = moodInfo();
    for (int32_t voice = 0; voice < kVoices; ++voice) {
        switch (mood.voices[static_cast<size_t>(voice)].role) {
            case DreamRole::Pad: voicePad(voice, at); break;
            case DreamRole::Drone: holdDrone(voice, at); break;
            default: break;
        }
    }
}

int32_t Dream::pickChord(int32_t from) noexcept {
    if (moodInfo().still) return 0;  // drone music stays on home
    const auto& mode = steps();
    if (from != 0 && awayFromHome_ >= kHomeAfter) return 0;
    // Any other chord the mode can rest on: home three times as likely, IV and vi twice.
    std::array<int32_t, 7> weights{};
    int32_t total = 0;
    for (int32_t d = 0; d < 7; ++d) {
        if (d == from || !restsOn(mode, d)) continue;
        weights[static_cast<size_t>(d)] = d == 0 ? 3 : (d == 3 || d == 5) ? 2 : 1;
        total += weights[static_cast<size_t>(d)];
    }
    auto pick = static_cast<int32_t>(uniform() * static_cast<float>(total) * 0.9999f);
    for (int32_t d = 0; d < 7; ++d) {
        pick -= weights[static_cast<size_t>(d)];
        if (weights[static_cast<size_t>(d)] > 0 && pick < 0) return d;
    }
    return 0;
}

int32_t Dream::forecast(DreamEvent* out, int32_t capacity, double ahead) const noexcept {
    if (!playing_ || out == nullptr || capacity <= 0) return 0;
    int32_t count = 0;
    const auto add = [&](const DreamEvent& e) {
        if (count < capacity) out[count++] = e;
    };
    const double now = now_ - origin_;
    const double until = now + ahead;
    const DreamMood& mood = moodInfo();

    // The chord now, and the next one.
    if (degree_ >= 0) {
        uint32_t notes = 0;
        int32_t root = 0;
        chord(notes, root);
        add({chordStarted_ - origin_, static_cast<float>(chordEnds_ - chordStarted_), 1.0f, notes,
             static_cast<int16_t>(root), 0, DreamEvent::Chord});
        const int32_t wantedKey = (std::clamp(settings_.key, 0, 11) + wander_) % 12;
        const int32_t key = wantedKey;
        const int32_t degree = wantedKey != key_ ? 0 : nextDegree_;
        uint32_t nextNotes = 0;
        int32_t nextRoot = 0;
        chordOf(key, degree, nextNotes, nextRoot);
        add({chordEnds_ - origin_, plan_.chordSeconds, 0.9f, nextNotes, static_cast<int16_t>(nextRoot), 0, DreamEvent::Chord});
    }

    // What the pads and drones hold, until the chord changes.
    for (int32_t voice = 0; voice < kVoices; ++voice) {
        const DreamRole role = mood.voices[static_cast<size_t>(voice)].role;
        if (role != DreamRole::Pad && role != DreamRole::Drone) continue;
        const bool drone = role == DreamRole::Drone;
        for (size_t i = 0; i < held_[static_cast<size_t>(voice)].size(); ++i) {
            const int16_t midi = held_[static_cast<size_t>(voice)][i];
            if (midi < 0) continue;
            const double since = heldSince_[static_cast<size_t>(voice)][i] - origin_;
            const double end = drone ? until + 60.0 : chordEnds_ - origin_ + kPadOverlap;
            add({since, static_cast<float>(end - since), 1.0f, 0, midi, static_cast<uint8_t>(voice),
                 drone ? DreamEvent::Drone : DreamEvent::Pad});
        }
    }

    // Phrase and glint notes ringing now, and those about to start. A Rhythm voice's strokes are
    // played notes too; they come last, below.
    for (const Played& p : played_) {
        const DreamRole role = mood.voices[p.voice].role;
        if (role != DreamRole::Phrases && role != DreamRole::Glints) continue;
        if (p.at + static_cast<double>(p.length) > now - 1.0) {
            add({p.at, p.length, 1.0f, 0, p.midi, p.voice, role == DreamRole::Glints ? DreamEvent::Glint : DreamEvent::Phrase, p.yours});
        }
    }
    for (int32_t i = 0; i < eventCount_; ++i) {
        const Event& e = events_[static_cast<size_t>(i)];
        const DreamRole role = mood.voices[e.voice].role;
        if (e.kind != EventKind::On || (role != DreamRole::Phrases && role != DreamRole::Glints)) continue;
        add({e.at - origin_, e.length, 1.0f, 0, e.midi, e.voice,
             role == DreamRole::Glints ? DreamEvent::Glint : DreamEvent::Phrase, e.yours});
    }

    // The loops ahead: this round as decided, later rounds as they stand now. Past the chord or the
    // section, a note may yet move or rest.
    const int32_t heard = heardLoops();
    const double settled = std::min(chordEnds_, sectionEnds_);
    for (int32_t voice = 0; voice < kVoices; ++voice) {
        const DreamVoice& v = mood.voices[static_cast<size_t>(voice)];
        if (v.role == DreamRole::Glints && degree_ >= 0) {
            const double at = nextGlint_ - origin_;
            if (at <= until) {
                add({at, 6.0f, nextGlint_ < chordEnds_ ? 1.0f : 0.6f, 0,
                     static_cast<int16_t>(glintPitch(v.octave)), static_cast<uint8_t>(voice), DreamEvent::Glint});
            }
        }
        if (v.role != DreamRole::Phrases) continue;
        for (int32_t index = 0; index < kLoops; ++index) {
            const Loop& loop = loops_[static_cast<size_t>(index)];
            const bool echoing = loop.echoCount > 0;
            for (int32_t round = 0; round < 4; ++round) {
                // The player's phrase is played in full the first time it comes round.
                const bool echo = echoing && round > 0;
                const bool sure = round == 0 || (echo && round == 1);
                if (!sure && index >= heard) break;
                const double start = loop.start + static_cast<double>(round) * loop.length;
                if (start - origin_ > until) break;
                const auto& notes = echo ? loop.echo : loop.notes;
                const int32_t count = echo ? loop.echoCount : loop.count;
                for (int32_t n = round == 0 ? loop.cursor : 0; n < count; ++n) {
                    const PhraseNote& note = notes[static_cast<size_t>(n)];
                    const double at = start + static_cast<double>(note.offset);
                    if (at - origin_ > until) break;
                    if (round == 0 && !loop.plays[static_cast<size_t>(n)]) continue;
                    if (resting_ && !note.yours) continue;
                    // Exact until the chord changes; after, the pad may move it by a semitone.
                    const float certainty = !sure ? 0.4f : at < settled ? 1.0f : 0.75f;
                    add({at - origin_, note.length, certainty, 0,
                         static_cast<int16_t>(phrasePitch(v.octave + lift_, notes.data(), count, n)), static_cast<uint8_t>(voice),
                         DreamEvent::Phrase, note.yours});
                }
            }
        }
    }

    // The drums' strokes, last, so a busy cycle never crowds out the notes above: those just
    // played and those scheduled.
    for (const Played& p : played_) {
        if (mood.voices[p.voice].role == DreamRole::Rhythm && p.at + static_cast<double>(p.length) > now - 1.0 && p.at <= now) {
            add({p.at, p.length, 1.0f, 0, p.midi, p.voice, DreamEvent::Stroke});
        }
    }
    for (int32_t i = 0; i < eventCount_; ++i) {
        const Event& e = events_[static_cast<size_t>(i)];
        if (e.kind == EventKind::On && mood.voices[e.voice].role == DreamRole::Rhythm && e.at - origin_ <= until) {
            add({e.at - origin_, e.length, 1.0f, 0, e.midi, e.voice, DreamEvent::Stroke});
        }
    }
    return count;
}

void Dream::voicePad(int32_t voice, double at) noexcept {
    const int32_t octave = moodInfo().voices[static_cast<size_t>(voice)].octave;
    if (moodInfo().still) {
        // Drone music: home and its drone note, open, with no third to make a chord of it.
        const int32_t home = pitch(octave, 0);
        const int32_t drone = home + moodInfo().droneStep;
        const std::array<int32_t, kPadNotes> notes = {home, drone, home + 12, energy() > 0.45f ? drone + 12 : -1};
        padClasses_ = 0;
        for (int32_t midi : notes) {
            if (midi >= 0) padClasses_ |= 1u << (midi % 12);
        }
        hold(voice, notes.data(), kPadNotes, 0.4f + 0.15f * energy(), at, kPadOverlap);
        return;
    }
    const int32_t root = pitch(octave, degree_);
    const int32_t second = pitch(octave, degree_ + 1);
    const int32_t third = pitch(octave, degree_ + 2);
    const int32_t fourth = pitch(octave, degree_ + 3);
    const int32_t fifth = pitch(octave, degree_ + 4);
    const int32_t seventh = pitch(octave, degree_ + 6);
    const float e = energy();

    // A colour for each chord. Open (root, fifth, ninth, and the third on top when it is fuller)
    // is the usual one; the others come now and then, where the mode has the notes for them.
    struct Colour {
        std::array<int32_t, kPadNotes> notes;
        int32_t weight;
    };
    const bool wholeStep = second - root == 2;
    const std::array<Colour, 5> colours = {{
        {{root, fifth, wholeStep ? second + 12 : root + 12, e > 0.45f ? third + 12 : -1}, 4},
        {{root, second, fifth, root + 12}, wholeStep ? 1 : 0},           // sus2
        {{root, fourth, fifth, root + 12}, fourth - root == 5 ? 1 : 0},  // sus4
        {{root, fifth, seventh, third + 12}, 1},                         // seventh
        {{third, fifth, root + 12, e > 0.45f ? fifth + 12 : -1}, 1},     // on its third
    }};
    int32_t total = 0;
    for (const Colour& c : colours) total += c.weight;
    auto pick = static_cast<int32_t>(uniform() * static_cast<float>(total) * 0.9999f);
    const Colour* chosen = &colours[0];
    for (const Colour& c : colours) {
        pick -= c.weight;
        if (c.weight > 0 && pick < 0) {
            chosen = &c;
            break;
        }
    }
    padClasses_ = 0;
    for (int32_t midi : chosen->notes) {
        if (midi >= 0) padClasses_ |= 1u << (midi % 12);
    }
    hold(voice, chosen->notes.data(), kPadNotes, 0.4f + 0.15f * e, at, kPadOverlap);
}

void Dream::hold(int32_t voice, const int32_t* midi, int32_t count, float velocity, double at, double overlap) noexcept {
    auto& held = held_[static_cast<size_t>(voice)];
    auto& ids = heldIds_[static_cast<size_t>(voice)];
    const auto wanted = [&](int32_t m) { return std::find(midi, midi + count, m) != midi + count; };
    // Notes the chords share are held on; the rest of the old chord fades under the new one.
    for (size_t i = 0; i < held.size(); ++i) {
        if (held[i] >= 0 && !wanted(held[i])) {
            release(voice, held[i], ids[i], at + overlap);
            held[i] = -1;
        }
    }
    double when = at;
    for (int32_t i = 0; i < count; ++i) {
        const int32_t m = midi[i];
        if (m < 0 || std::find(held.begin(), held.end(), m) != held.end()) continue;
        auto slot = std::find(held.begin(), held.end(), static_cast<int16_t>(-1));
        if (slot == held.end()) break;
        const uint32_t id = note(voice, m, velocity * (0.9f + 0.2f * uniform()), when, 0.0);
        if (id == 0) break;
        *slot = static_cast<int16_t>(m);
        ids[static_cast<size_t>(slot - held.begin())] = id;
        heldSince_[static_cast<size_t>(voice)][static_cast<size_t>(slot - held.begin())] = when;
        when += 0.08 + 0.12 * uniform();  // a breath apart, never struck together
    }
}

void Dream::holdDrone(int32_t voice, double at) noexcept {
    const int32_t home = pitch(moodInfo().voices[static_cast<size_t>(voice)].octave, 0);
    if (home == droneKey_) return;
    droneKey_ = home;
    const std::array<int32_t, 2> notes = {home, home + moodInfo().droneStep};
    hold(voice, notes.data(), 2, 0.4f, at, kPadOverlap * 2.0);
}

void Dream::writePhrase(Loop& loop) noexcept {
    // A phrase sits in the first part of its loop, so it is followed by silence. Its shape is one of
    // a few, so the loops of a piece do not all sound alike.
    const auto length = static_cast<float>(loop.length);
    const float at = 0.1f * uniform() * length;
    const float shape = uniform();
    if (shape < 0.45f) {
        // A few notes, a step or a leap apart.
        loop.count = 1 + (uniform() < 0.75f ? 1 : 0) + (uniform() < 0.35f ? 1 : 0);
        int32_t degree = static_cast<int32_t>(uniform() * 7.99f);
        float when = at;
        for (int32_t i = 0; i < loop.count; ++i) {
            loop.notes[static_cast<size_t>(i)] = {when, static_cast<int8_t>(degree), 0.32f + 0.2f * uniform(),
                                                  3.0f + 3.0f * uniform()};
            when += 0.7f + 2.6f * uniform();
            const int32_t moves[] = {-3, -2, -1, 1, 2, 3, 4};
            degree += moves[static_cast<size_t>(uniform() * 6.99f)];
            if (degree < 0) degree = -degree;
            if (degree > kHighestDegree) degree = 2 * kHighestDegree - degree;
        }
    } else if (shape < 0.65f) {
        // An arpeggio up the chord of the mode, ringing into itself.
        loop.count = 3 + (uniform() < 0.5f ? 1 : 0);
        const int32_t base = static_cast<int32_t>(uniform() * 2.99f);
        const int32_t steps[] = {0, 2, 4, 7};
        const float gap = 0.3f + 0.25f * uniform();
        for (int32_t i = 0; i < loop.count; ++i) {
            loop.notes[static_cast<size_t>(i)] = {at + gap * static_cast<float>(i),
                                                  static_cast<int8_t>(std::min(base + steps[i], kHighestDegree)),
                                                  0.36f - 0.04f * static_cast<float>(i) + 0.08f * uniform(),
                                                  4.0f + 3.0f * uniform()};
        }
    } else if (shape < 0.82f) {
        // A call, and its answer a step higher.
        loop.count = 4;
        const int32_t a = static_cast<int32_t>(uniform() * 6.99f);
        const int32_t b = std::clamp(a + (uniform() < 0.5f ? -1 : 2), 0, kHighestDegree - 1);
        const float gap = 0.8f + 0.8f * uniform();
        const float answer = 3.5f + 1.5f * uniform();
        loop.notes[0] = {at, static_cast<int8_t>(a), 0.38f, 4.0f};
        loop.notes[1] = {at + gap, static_cast<int8_t>(b), 0.32f, 4.0f};
        loop.notes[2] = {at + answer, static_cast<int8_t>(std::min(a + 1, kHighestDegree)), 0.34f, 4.0f};
        loop.notes[3] = {at + answer + gap, static_cast<int8_t>(std::min(b + 1, kHighestDegree)), 0.28f, 5.0f};
    } else {
        // One long note: in a raga, on a note the phrases rest on.
        loop.count = 1;
        const float draw = uniform();
        int32_t degree = static_cast<int32_t>(draw * 7.99f);
        if (const uint8_t dwell = moodInfo().dwell; dwell != 0) {
            std::array<int32_t, 7> rests{};
            int32_t restCount = 0;
            for (int32_t d = 0; d < 7; ++d) {
                if ((dwell >> d & 1u) != 0) rests[static_cast<size_t>(restCount++)] = d;
            }
            degree = rests[static_cast<size_t>(std::min(static_cast<int32_t>(draw * static_cast<float>(restCount)), restCount - 1))];
        }
        loop.notes[0] = {at, static_cast<int8_t>(degree), 0.4f + 0.12f * uniform(), 7.0f + 2.0f * uniform()};
    }
}

void Dream::roll(Loop& loop) noexcept {
    // One loop when sparse, all three when full; the others keep their time in silence.
    const float e = energy();
    const auto index = static_cast<int32_t>(&loop - loops_.data());
    const bool heard = index < heardLoops();
    const float chance = 0.5f + 0.45f * e;
    // Four draws for the loop's own phrases, as before echoes could be longer, so every piece kept
    // still plays as it did.
    const int32_t draws = std::max(loop.count, 4);
    for (int32_t i = 0; i < draws; ++i) loop.plays[static_cast<size_t>(i)] = uniform() < chance && heard;
}

void Dream::playNote(int32_t voice, const Loop& loop, int32_t index, double at) noexcept {
    const PhraseNote& n = loop.notes[static_cast<size_t>(index)];
    const DreamMood& mood = moodInfo();
    const float e = energy();
    const int32_t octave = mood.voices[static_cast<size_t>(voice)].octave + lift_;
    const double when = at + 0.04 * (uniform() - 0.5);
    const int32_t midi = phrasePitch(octave, loop.notes.data(), loop.count, index);
    const float velocity = n.velocity * (0.85f + 0.3f * uniform()) * (0.85f + 0.3f * e);
    // An ornament: the note reached from a quick touch of the one above (a kan, a grace note).
    if (mood.grace > 0.0f && !n.yours && uniform() < mood.grace) {
        const int32_t above = pitch(octave, phraseDegree(n.degree + 1, false));
        if (above != midi) note(voice, above, velocity * 0.5f, when - 0.11, 0.13);
    }
    note(voice, midi, velocity, when, static_cast<double>(n.length), n.yours);
}

int32_t Dream::phrasePitch(int32_t octave, const PhraseNote* notes, int32_t count, int32_t index) const noexcept {
    const DreamMood& mood = moodInfo();
    const PhraseNote& n = notes[index];
    const int32_t degree = phraseDegree(n.degree, n.yours);
    int32_t midi = pitch(octave, degree);
    // Coming down, a degree may take its descending form (a raga's avaroha, Rast's B flat).
    if (scale_ == 0 && !n.yours) {
        const bool falling = index > 0 ? notes[index - 1].degree > n.degree : count > 1 && notes[1].degree < n.degree;
        const int32_t step = ((degree % 7) + 7) % 7;
        if (falling) midi += mood.down[static_cast<size_t>(plan_.mode)][static_cast<size_t>(step)];
    }
    // Drone music leans on the notes beside the drone; other moods keep off them.
    return mood.still ? midi : avoidClash(midi);
}

void Dream::evolve(Loop& loop) noexcept {
    // Slowly, the loop becomes another one.
    const float change = uniform();
    if (loop.count <= 0 || change < 0.06f) {
        writePhrase(loop);
    } else if (change < 0.12f) {
        // The whole phrase a step up or down the mode.
        const int32_t step = uniform() < 0.5f ? -1 : 1;
        for (int32_t i = 0; i < loop.count; ++i) {
            PhraseNote& n = loop.notes[static_cast<size_t>(i)];
            n.degree = static_cast<int8_t>(std::clamp(n.degree + step, 0, kHighestDegree));
            n.yours = false;
        }
    } else if (change < 0.38f) {
        PhraseNote& n = loop.notes[static_cast<size_t>(uniform() * (static_cast<float>(loop.count) - 0.001f))];
        const int32_t moves[] = {-2, -1, 1, 2};
        n.degree = static_cast<int8_t>(std::clamp(n.degree + moves[static_cast<size_t>(uniform() * 3.99f)], 0, kHighestDegree));
        n.yours = false;
    } else if (change < 0.48f) {
        PhraseNote& n = loop.notes[static_cast<size_t>(uniform() * (static_cast<float>(loop.count) - 0.001f))];
        n.offset = std::max(0.0f, n.offset + 0.8f * (uniform() - 0.5f));
    }
    // Offsets must stay in order, so the notes of a time round are played in turn.
    std::sort(loop.notes.begin(), loop.notes.begin() + loop.count,
              [](const PhraseNote& a, const PhraseNote& b) { return a.offset < b.offset; });
}

void Dream::glint(int32_t voice, double at) noexcept {
    if (degree_ < 0) return;
    const int32_t octave = moodInfo().voices[static_cast<size_t>(voice)].octave;
    // Root, third or fifth, chosen a glint ahead so it can be shown coming.
    note(voice, glintPitch(octave), 0.3f + 0.15f * uniform(), at, 4.0 + 5.0 * uniform());
    nextGlintStep_ = 2 * static_cast<int32_t>(uniform() * 2.99f);
}

int32_t Dream::glintPitch(int32_t octave) const noexcept {
    // In drone music a glint keeps to the notes the phrases use, so a raga's missing note never rings.
    return moodInfo().still ? pitch(octave, phraseDegree(degree_ + nextGlintStep_, false))
                            : pitch(octave, degree_ + nextGlintStep_);
}

void Dream::stroke(int32_t voice, double at) noexcept {
    const DreamMood& mood = moodInfo();
    const std::string_view cycle = mood.rhythm != nullptr ? mood.rhythm : "";
    if (cycle.empty()) return;
    const char c = cycle[static_cast<size_t>(strokeIndex_ % static_cast<int32_t>(cycle.size()))];
    ++strokeIndex_;
    const float e = energy();
    // The soft strokes fill the cycle out when it is fuller, and fall away when it rests.
    const bool soft = c == 'd' || c == 't' || c == 'k';
    if (c == '.' || (soft && (resting_ || e < 0.25f))) return;
    const double when = at + 0.012 * (static_cast<double>(uniform()) - 0.5);
    const float v = (0.85f + 0.3f * uniform()) * (0.7f + 0.4f * e);
    // General MIDI hand drums: the low drum (36), and the open (64, 63) and muted (62) heads.
    switch (c) {
        case 'D':
            note(voice, 36, 0.3f * v, when, 0.5);
            note(voice, 64, 0.5f * v, when, 0.5);
            break;
        case 'd': note(voice, 64, 0.3f * v, when, 0.4); break;
        case 'T': note(voice, 63, 0.46f * v, when, 0.35); break;
        case 't': note(voice, 63, 0.27f * v, when, 0.3); break;
        case 'k': note(voice, 62, 0.24f * v, when, 0.2); break;
        case 'g': note(voice, 36, 0.4f * v, when, 0.5); break;
        default: break;
    }
}

// ---- The player at the keyboard ---------------------------------------------------------------

void Dream::hear(int32_t midi, float velocity, bool on, double now) noexcept {
    if (midi < 0 || midi >= kNotes) return;
    const auto m = static_cast<size_t>(midi);
    if (on) {
        if (!heard_[m]) ++heardCount_;
        heard_[m] = true;
        lastHeard_ = now;
        followAt_ = now + 0.12;  // the notes of a chord are never quite together
        if (playing_ && phraseCount_ < kPhraseNotes) {
            phrase_[static_cast<size_t>(phraseCount_++)] = {now, -1.0, velocity, static_cast<int16_t>(midi)};
        }
        return;
    }
    if (heard_[m]) --heardCount_;
    heard_[m] = false;
    for (int32_t i = 0; i < phraseCount_; ++i) {
        Heard& h = phrase_[static_cast<size_t>(i)];
        if (h.midi == midi && h.off < 0.0) h.off = now;
    }
}

bool Dream::hearing() const noexcept { return heardCount_ > 0 || now_ - lastHeard_ < kHearSeconds; }

float Dream::room(int32_t voice) const noexcept {
    if (!playing_ || voice < 0 || voice >= kVoices) return 1.0f;
    const DreamRole role = moodInfo().voices[static_cast<size_t>(voice)].role;
    return role == DreamRole::Phrases || role == DreamRole::Glints ? room_ : 1.0f;
}

float Dream::breath() const noexcept {
    const DreamMood& mood = moodInfo();
    if (!playing_ || mood.breathSeconds <= 0.0f) return -1.0f;
    // In on a half cosine, out on a longer one: smooth at both turns, as breathing is.
    const double period = mood.breathSeconds;
    const double t = std::fmod(std::max(now_ - origin_, 0.0), period) / period;
    const double in = std::clamp(static_cast<double>(mood.breathIn), 0.1, 0.9);
    const double full = t < in ? 0.5 - 0.5 * std::cos(kPi * t / in) : 0.5 + 0.5 * std::cos(kPi * (t - in) / (1.0 - in));
    return static_cast<float>(full);
}

float Dream::breathGain(int32_t voice) const noexcept {
    if (voice < 0 || voice >= kVoices) return 1.0f;
    const float full = breath();
    if (full < 0.0f) return 1.0f;
    const DreamRole role = moodInfo().voices[static_cast<size_t>(voice)].role;
    if (role != DreamRole::Pad && role != DreamRole::Drone) return 1.0f;
    // About 12 dB from empty to full: clearly a swell, never gone.
    return std::pow(10.0f, -0.6f * (1.0f - full));
}

int32_t Dream::heardLoops() const noexcept {
    const float e = energy();
    return 1 + (e >= 0.34f ? 1 : 0) + (e >= 0.67f ? 1 : 0);
}

void Dream::listen(double now, double dt, double horizon) noexcept {
    const uint32_t flags = settings_.listen;
    const bool playing = hearing();

    // Making room: down in a third of a second as you start, back in a second or two after.
    const float target = (flags & kDreamMakeRoom) != 0 && playing ? kRoomGain : 1.0f;
    const double seconds = target < room_ ? 0.3 : 1.5;
    room_ += (target - room_) * static_cast<float>(1.0 - std::exp(-dt / seconds));
    if (std::abs(room_ - target) < 1e-3f) room_ = target;

    // A chord of the key held down: the pad moves to it at once.
    if (followAt_ >= 0.0 && now >= followAt_) {
        followAt_ = -1.0;
        if ((flags & kDreamFollowChords) != 0 && degree_ >= 0) {
            const int32_t wanted = heldDegree();
            if (wanted >= 0 && wanted != degree_) {
                nextDegree_ = wanted;
                changeChord(now);
            }
        }
    }

    // Waiting: the chord stays while you play, though not past two and a half of its usual length.
    if ((flags & kDreamWaitForMe) != 0 && playing && degree_ >= 0 && chordEnds_ <= horizon + 0.5 &&
        chordEnds_ - chordStarted_ < 2.5 * static_cast<double>(plan_.chordSeconds)) {
        chordEnds_ = horizon + 0.5;
    }

    // A phrase ends with a silence; then it is echoed, or forgotten.
    if (phraseCount_ > 0 && heardCount_ == 0 && now - lastHeard_ >= kEchoGap) {
        if ((flags & kDreamEchoMe) != 0 && phraseCount_ >= 2) echoPhrase(now);
        phraseCount_ = 0;
    }
}

int32_t Dream::heldDegree() const noexcept {
    if (heardCount_ < 2) return -1;
    uint32_t held = 0;
    int32_t lowest = -1;
    for (int32_t m = 0; m < kNotes; ++m) {
        if (!heard_[static_cast<size_t>(m)]) continue;
        held |= 1u << (m % 12);
        if (lowest < 0) lowest = m % 12;
    }
    const auto& mode = steps();
    int32_t best = -1, bestScore = 0;
    for (int32_t d = 0; d < 7; ++d) {
        if (!restsOn(mode, d)) continue;
        uint32_t triad = 0;
        for (int32_t step = 0; step <= 4; step += 2) triad |= 1u << ((key_ + mode[static_cast<size_t>((d + step) % 7)]) % 12);
        const int32_t root = (key_ + mode[static_cast<size_t>(d)]) % 12;
        const int32_t matches = std::popcount(held & triad);
        const int32_t extras = std::popcount(held & ~triad);
        if (matches < 2 || extras >= matches) continue;
        // The notes it shares first, then the bass, then staying where it is.
        const int32_t score = 4 * matches - 3 * extras + (lowest == root ? 3 : 0) + (d == degree_ ? 1 : 0);
        if (score > bestScore) {
            best = d;
            bestScore = score;
        }
    }
    return best;
}

void Dream::echoPhrase(double now) noexcept {
    const DreamMood& mood = moodInfo();
    int32_t voice = -1;
    for (int32_t v = 0; v < kVoices && voice < 0; ++v) {
        if (mood.voices[static_cast<size_t>(v)].role == DreamRole::Phrases) voice = v;
    }
    if (voice < 0) return;
    // The loop heard now that can play it soonest, so it is not long in coming back: one whose
    // round has not begun takes it in that round, the others in the next.
    Loop* target = nullptr;
    double soonest = 0.0;
    const int32_t heard = heardLoops();
    for (int32_t i = 0; i < heard; ++i) {
        Loop& loop = loops_[static_cast<size_t>(i)];
        const bool waiting = loop.cursor == 0 && loop.start > now + kLookahead + 0.5;
        const double at = waiting ? loop.start : loop.start + loop.length;
        if (target == nullptr || at < soonest) {
            target = &loop;
            soonest = at;
        }
    }
    if (target == nullptr) return;
    const bool thisRound = target->cursor == 0 && target->start > now + kLookahead + 0.5;

    const int32_t octave = mood.voices[static_cast<size_t>(voice)].octave + lift_;
    const double first = phrase_[0].at;
    const double span = phrase_[static_cast<size_t>(phraseCount_ - 1)].at - first;
    // A phrase longer than the loop has room for is played faster.
    const double scale = std::min(1.0, 0.6 * target->length / std::max(span, 1e-3));
    for (int32_t i = 0; i < phraseCount_; ++i) {
        const Heard& h = phrase_[static_cast<size_t>(i)];
        // The nearest degree of the mode, then into the dream's own register, an octave at a time.
        int32_t degree = 0;
        int32_t distance = 1 << 20;
        for (int32_t d = -28; d <= kHighestDegree + 28; ++d) {
            const int32_t away = std::abs(pitch(octave, d) - h.midi);
            if (away < distance) {
                distance = away;
                degree = d;
            }
        }
        while (degree < 0) degree += 7;
        while (degree > kHighestDegree) degree -= 7;
        const double held = (h.off < 0.0 ? now : h.off) - h.at;
        target->echo[static_cast<size_t>(i)] = {0.2f + static_cast<float>((h.at - first) * scale), static_cast<int8_t>(degree),
                                                std::clamp(0.18f + 0.3f * h.velocity, 0.2f, 0.5f),
                                                std::clamp(static_cast<float>(held) * 1.5f + 2.0f, 3.0f, 7.0f), true};
    }
    target->echoCount = phraseCount_;
    if (thisRound) {
        // In this round, which has not begun: it takes the place of what the loop was to play.
        target->notes = target->echo;
        target->count = target->echoCount;
        target->echoCount = 0;
        std::fill(target->plays.begin(), target->plays.end(), true);
    }
}

void Dream::nextRound(Loop& loop) noexcept {
    loop.start += loop.length;
    loop.cursor = 0;
    if (loop.echoCount > 0) {
        loop.notes = loop.echo;
        loop.count = loop.echoCount;
        loop.echoCount = 0;
        std::fill(loop.plays.begin(), loop.plays.end(), true);
        return;
    }
    evolve(loop);
    roll(loop);
}

}  // namespace hk

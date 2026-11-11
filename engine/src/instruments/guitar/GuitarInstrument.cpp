/**
 * @file GuitarInstrument.cpp
 * @brief Strings, the pluck and the body of a classical guitar.
 */
#include "instruments/guitar/GuitarInstrument.h"

#include <algorithm>
#include <cmath>
#include <iterator>

#include "dsp/MathUtil.h"
#include "model/Temperament.h"
#include "voice/ModalKernel.h"

namespace hk {
namespace {

constexpr float kOutputGain = 0.3f;       ///< Sets the library level (preset_levels.py).
constexpr float kSilent = 2e-5f;
constexpr float kPedalDown = 0.5f;
constexpr double kMaxPartialHz = 12000.0;
constexpr double kMaxModeRatio = 0.45;    ///< Modes above this share of the sample rate are left out.

/**
 * Standard tuning. A wound bass is silk-cored nylon wrapped in fine wire. The windings rub as it
 * moves, which kills its upper partials far faster than plain nylon, and it is thumbed, with a
 * softer contact. Left ringing, those partials are what makes a string sound like a spring.
 */
struct OpenString {
    int32_t midi;
    double inharmonicity;
    double materialLoss;   ///< Multiplies the material's rate.
    double highLoss;       ///< Multiplies the high-frequency rate.
    double contact;        ///< Multiplies the finger's corner frequency.
    double glide;          ///< Multiplies the stretch of a hard pluck. Wound strings stretch less.
};

/** One instrument: its strings and how they are played. The body is in BodyShape. */
struct Tuning {
    std::array<OpenString, GuitarInstrument::kStrings> strings;
    int32_t count;          ///< Strings it has, from the lowest.
    int32_t lowest, highest;
    int32_t highestFret;
    double airLoss;         ///< Multiplies the rate lost to air. A heavy steel string barely notices it.
    double drain;           ///< Multiplies what the body takes. A solid bass's cabinet takes nothing.
    double handNear, handSpan;  ///< Where the hand can pluck, as a share of the string from the bridge.
    double pickup;          ///< Where a magnetic pickup hears the string, or 0 for none.
    float gain;
};

constexpr size_t kDoubleBass = 2, kElectricBass = 3, kDreadnought = 4, kAuditorium = 5, kArchtop = 6, kSingleCoil = 7, kHumbucker = 8;

constexpr OpenString kNoString{0, 0.0, 1.0, 1.0, 1.0, 1.0};
constexpr Tuning kClassical = {
    {{{40, 1.2e-5, 1.5, 2.5, 0.65, 0.35},
      {45, 1.5e-5, 1.5, 2.5, 0.7, 0.35},
      {50, 2.0e-5, 1.4, 2.2, 0.75, 0.35},
      {55, 4.0e-5, 1.0, 1.0, 1.0, 1.0},
      {59, 5.0e-5, 1.0, 1.0, 1.0, 1.0},
      {64, 3.0e-5, 1.0, 1.0, 1.0, 1.0}}},
    6, 40, 88, 19, 1.0, 1.0, 0.07, 0.22, 0.0, 1.0f};  // E2 to E6: the 24th fret of the top string

/**
 * Tuned in fourths, E1 to G2. Heavy wound strings under a fat finger: the upper partials die within
 * a moment, leaving the round bloom of the low ones. The finger pulls near the end of the fingerboard,
 * a quarter of the way along the string, which is why the note has so little edge.
 */
constexpr Tuning kUpright = {
    {{{28, 6.0e-5, 1.2, 3.0, 1.5, 0.2},
      {33, 5.0e-5, 1.2, 3.0, 1.6, 0.2},
      {38, 4.0e-5, 1.2, 3.0, 1.7, 0.2},
      {43, 3.0e-5, 1.2, 3.0, 1.8, 0.2},
      kNoString, kNoString}},
    4, 28, 67, 24, 0.35, 0.2, 0.2, 0.12, 0.0, 0.7f};

/** Roundwound steel on a solid body. It rings for a long time, and the sound is the pickup's. */
constexpr Tuning kElectric = {
    {{{28, 2.0e-4, 0.5, 0.8, 1.2, 0.2},
      {33, 1.5e-4, 0.5, 0.8, 1.2, 0.2},
      {38, 1.0e-4, 0.5, 0.8, 1.3, 0.2},
      {43, 8.0e-5, 0.5, 0.8, 1.4, 0.2},
      kNoString, kNoString}},
    4, 28, 67, 21, 0.3, 0.0, 0.14, 0.14, 0.26, 0.4f};

/** Bronze-wound steel: stiffer than nylon, far brighter, and it keeps its top for much longer. */
constexpr Tuning kSteel = {
    {{{40, 5.0e-5, 0.6, 0.7, 1.2, 0.35},
      {45, 4.5e-5, 0.6, 0.7, 1.2, 0.35},
      {50, 4.0e-5, 0.6, 0.7, 1.3, 0.35},
      {55, 6.0e-5, 0.6, 0.7, 1.3, 0.4},
      {59, 8.0e-5, 0.5, 0.6, 1.5, 0.6},
      {64, 7.0e-5, 0.5, 0.6, 1.5, 0.6}}},
    6, 40, 88, 20, 0.8, 0.8, 0.09, 0.2, 0.0, 0.6f};

/** Heavy flatwounds on a floating bridge: a short, even note, heard through a pickup at the neck. */
constexpr Tuning kArch = {
    {{{40, 5.0e-5, 1.6, 2.4, 0.9, 0.2},
      {45, 4.5e-5, 1.6, 2.4, 0.9, 0.2},
      {50, 4.0e-5, 1.6, 2.4, 1.0, 0.2},
      {55, 5.0e-5, 1.6, 2.4, 1.0, 0.2},
      {59, 7.0e-5, 1.4, 2.0, 1.2, 0.3},
      {64, 6.0e-5, 1.4, 2.0, 1.2, 0.3}}},
    6, 40, 88, 20, 1.0, 0.5, 0.1, 0.22, 0.3, 0.33f};

/** Light steel on a solid body. A narrow pickup by the bridge hears a lot of upper partials. */
constexpr Tuning kBladeCoil = {
    {{{40, 6.0e-5, 0.4, 0.5, 1.5, 0.3},
      {45, 5.5e-5, 0.4, 0.5, 1.5, 0.3},
      {50, 5.0e-5, 0.4, 0.5, 1.6, 0.3},
      {55, 7.0e-5, 0.4, 0.5, 1.6, 0.4},
      {59, 9.0e-5, 0.4, 0.5, 1.8, 0.7},
      {64, 8.0e-5, 0.4, 0.5, 1.8, 0.7}}},
    6, 40, 88, 21, 0.3, 0.0, 0.1, 0.18, 0.13, 0.2f};

/** The same strings at the neck, through a pickup two coils wide, which is rounder and stronger. */
constexpr Tuning kNeckHumbucker = {
    {{{40, 6.0e-5, 0.5, 0.9, 1.2, 0.3},
      {45, 5.5e-5, 0.5, 0.9, 1.2, 0.3},
      {50, 5.0e-5, 0.5, 0.9, 1.3, 0.3},
      {55, 7.0e-5, 0.5, 0.9, 1.3, 0.4},
      {59, 9.0e-5, 0.5, 0.8, 1.4, 0.7},
      {64, 8.0e-5, 0.5, 0.8, 1.4, 0.7}}},
    6, 40, 88, 22, 0.3, 0.0, 0.1, 0.18, 0.25, 0.28f};

constexpr const Tuning& tuningOf(size_t type) noexcept {
    switch (type) {
        case kDoubleBass: return kUpright;
        case kElectricBass: return kElectric;
        case kDreadnought: case kAuditorium: return kSteel;
        case kArchtop: return kArch;
        case kSingleCoil: return kBladeCoil;
        case kHumbucker: return kNeckHumbucker;
        default: return kClassical;
    }
}

// Loss of a nylon string as an amplitude rate: air, which moves a slow string most, then the
// material. T60 runs from about 6 s at 80 Hz to 5 s at 1 kHz and about 1.5 s at 3 kHz.
constexpr double kAirLoss = 0.9, kAirLossHz = 110.0, kMaterialLoss = 0.0008, kHighLoss = 4e-7;
constexpr double kBodyDrain = 2.0;        ///< Extra rate on a body resonance, for the coupled polarisation.
constexpr double kCoupledLoss = 1.3;      ///< The coupled polarisation also loses more everywhere.
constexpr double kPitchSpread = 2e-4;     ///< The two polarisations differ slightly, so they beat.
constexpr float kAlongTopLevel = 0.32f;   ///< Motion along the top reaches the bridge far more weakly.
constexpr float kCoupledShare = 0.55f, kAlongTopShare = 0.85f;  ///< A finger stroke is mostly sideways.

constexpr double kFleshCornerHz = 500.0, kNailCornerHz = 10000.0;  ///< Where the pluck starts to roll off.
constexpr float kCutSeconds = 0.008f;         ///< A new note on the string stops the last one.
constexpr float kGlideSeconds = 0.07f;        ///< A stretched string settles this quickly.
constexpr double kGlideCents = 6.0;           ///< On the hardest pluck.
constexpr float kTouchSeconds = 0.004f;
constexpr float kNoiseLevel = 5.0f;           ///< Finger Noise at full is plainly audible.
constexpr float kThumpSeconds = 0.012f;
constexpr float kThumpLevel = 0.5f;           ///< The knock of the top that gives a note its wood.
constexpr double kOpenRingSeconds = 2.5;
constexpr double kCoincidenceHz = 4.0;        ///< How close partials must be for an open string to answer.
constexpr int32_t kWakePartials = 12;
constexpr float kOpenLevel = 0.5f;            ///< How strongly an open string answers.

/** One resonance of the box: frequency, strength, Q and which side of the guitar it favours. */
struct BodySpec {
    float hz, gain, q, pan;
};
// Air (Helmholtz) near 100 Hz, the top's main mode near 200 Hz, then denser plate modes. The spacing
// follows published classical guitar measurements.
constexpr std::array<BodySpec, GuitarInstrument::kLowBodyModes> kGuitarBody = {{
    {102, 1.10f, 14, -0.10f}, {196, 2.00f, 16, 0.05f}, {228, 1.00f, 14, -0.20f}, {298, 0.95f, 12, 0.30f},
    {372, 0.80f, 11, -0.30f}, {435, 0.85f, 10, 0.25f}, {534, 0.70f, 9, -0.20f}, {620, 0.55f, 9, 0.30f},
    {735, 0.32f, 11, -0.30f}, {870, 0.32f, 10, 0.25f}, {1020, 0.28f, 9, -0.20f}, {1240, 0.24f, 9, 0.20f},
    {1560, 0.20f, 8, -0.20f}, {2050, 0.16f, 7, 0.20f},
}};
// A box the size of a person: air near 60 Hz, the top a little above 100, and everything lower and
// closer together than on a guitar. That low, wide bloom is what carries a walking line in a room.
constexpr std::array<BodySpec, GuitarInstrument::kLowBodyModes> kUprightBody = {{
    {58, 1.40f, 10, -0.05f}, {96, 1.60f, 12, 0.10f}, {122, 1.60f, 12, -0.15f}, {150, 1.10f, 11, 0.20f},
    {186, 1.00f, 10, -0.20f}, {232, 0.85f, 10, 0.25f}, {288, 0.75f, 9, -0.20f}, {352, 0.60f, 9, 0.30f},
    {435, 0.45f, 9, -0.30f}, {530, 0.36f, 8, 0.25f}, {640, 0.28f, 8, -0.20f}, {790, 0.22f, 7, 0.20f},
    {980, 0.16f, 7, -0.20f}, {1300, 0.12f, 6, 0.20f},
}};
// No box: Body is a bass cabinet, a big speaker with a low thump and a little growl in the mids.
constexpr std::array<BodySpec, GuitarInstrument::kLowBodyModes> kCabinet = {{
    {62, 2.00f, 3, 0.0f}, {105, 1.20f, 3, 0.0f}, {170, 0.60f, 3, 0.0f}, {260, 0.50f, 3, 0.0f},
    {400, 0.45f, 3, 0.0f}, {620, 0.50f, 3, 0.0f}, {850, 0.55f, 3, 0.0f}, {1150, 0.45f, 3, 0.0f},
    {1500, 0.35f, 3, 0.0f}, {1900, 0.25f, 3, 0.0f}, {2400, 0.18f, 3, 0.0f}, {3000, 0.12f, 3, 0.0f},
    {3600, 0.08f, 3, 0.0f}, {4300, 0.05f, 3, 0.0f},
}};

// A big steel-string box: a strong low end, and a top that throws its upper modes further.
constexpr std::array<BodySpec, GuitarInstrument::kLowBodyModes> kSteelBody = {{
    {98, 1.30f, 14, -0.10f}, {172, 2.20f, 16, 0.05f}, {208, 1.10f, 14, -0.20f}, {280, 1.00f, 12, 0.30f},
    {366, 0.90f, 11, -0.30f}, {450, 0.90f, 10, 0.25f}, {560, 0.80f, 9, -0.20f}, {680, 0.70f, 9, 0.30f},
    {820, 0.50f, 11, -0.30f}, {990, 0.50f, 10, 0.25f}, {1200, 0.45f, 9, -0.20f}, {1500, 0.40f, 9, 0.20f},
    {1950, 0.32f, 8, -0.20f}, {2600, 0.26f, 7, 0.20f},
}};
// A carved top with f-holes: little low end and a strong, focused middle.
constexpr std::array<BodySpec, GuitarInstrument::kLowBodyModes> kArchBody = {{
    {125, 0.70f, 8, -0.10f}, {210, 0.90f, 8, 0.10f}, {300, 1.10f, 6, -0.15f}, {410, 1.30f, 5, 0.20f},
    {560, 1.30f, 5, -0.20f}, {760, 1.10f, 5, 0.20f}, {1000, 0.90f, 5, -0.20f}, {1300, 0.70f, 5, 0.20f},
    {1650, 0.50f, 5, -0.20f}, {2100, 0.36f, 5, 0.20f}, {2600, 0.24f, 5, -0.20f}, {3200, 0.14f, 5, 0.20f},
    {3900, 0.08f, 5, -0.20f}, {4700, 0.04f, 5, 0.20f},
}};
// A twelve-inch speaker: a presence rise near 2.5 kHz, then a cliff.
constexpr std::array<BodySpec, GuitarInstrument::kLowBodyModes> kGuitarCabinet = {{
    {105, 0.80f, 2.5f, 0.0f}, {190, 0.80f, 3, 0.0f}, {320, 0.70f, 3, 0.0f}, {480, 0.70f, 3, 0.0f},
    {700, 0.80f, 3, 0.0f}, {1000, 0.90f, 3, 0.0f}, {1400, 1.00f, 3, 0.0f}, {1900, 1.10f, 3, 0.0f},
    {2500, 1.20f, 3, 0.0f}, {3100, 0.90f, 3, 0.0f}, {3800, 0.50f, 3, 0.0f}, {4500, 0.25f, 3, 0.0f},
    {5300, 0.10f, 3, 0.0f}, {6200, 0.04f, 3, 0.0f},
}};

/** The resonant part of an instrument, and what gets past it. */
struct BodyShape {
    const std::array<BodySpec, GuitarInstrument::kLowBodyModes>* spec;
    float pitch;           ///< Multiplies every resonance.
    float highs;           ///< Multiplies the upper modes and the dense radiation.
    float denseLowHz, denseHighHz;  ///< Where the top radiates diffusely.
    float bassLevel, bassHz;  ///< Below the air mode the box still moves as a whole.
    float piezoLevel;      ///< The string, direct.
};
/** Cedar is lighter and warmer. Spruce is stiffer, so its modes sit higher and its top carries more. */
constexpr std::array<BodyShape, GuitarInstrument::kBodyTypeCount> kBodyShapes = {{
    {&kGuitarBody, 0.98f, 0.8f, 500.0f, 6500.0f, 0.4f, 170.0f, 0.3f},
    {&kGuitarBody, 1.04f, 1.25f, 500.0f, 6500.0f, 0.4f, 170.0f, 0.3f},
    {&kUprightBody, 1.0f, 1.0f, 280.0f, 3000.0f, 0.5f, 80.0f, 0.3f},
    {&kCabinet, 1.0f, 0.6f, 800.0f, 6000.0f, 1.0f, 900.0f, 1.25f},
    {&kSteelBody, 1.0f, 1.3f, 600.0f, 8000.0f, 0.5f, 150.0f, 0.3f},
    {&kSteelBody, 1.12f, 1.5f, 700.0f, 9000.0f, 0.35f, 180.0f, 0.3f},
    {&kArchBody, 1.0f, 0.7f, 500.0f, 4500.0f, 0.8f, 700.0f, 1.0f},
    {&kGuitarCabinet, 1.0f, 0.4f, 1500.0f, 5500.0f, 0.6f, 1500.0f, 1.0f},
    {&kGuitarCabinet, 0.92f, 0.3f, 1500.0f, 5000.0f, 0.7f, 1200.0f, 1.0f},
}};
constexpr float kDenseQ = 14.0f;
constexpr float kDenseGain = 0.5f;        ///< At the bottom of the range. It falls with frequency.
constexpr float kDenseTilt = 0.2f;        ///< Gain falls as frequency to this power.
constexpr float kAirCornerHz = 11000.0f;

const float kNoInput[256] = {};  ///< The kernel reads these whatever the input, one per mode.

}  // namespace

GuitarInstrument::GuitarInstrument(const ParameterStore& params, double sampleRate) : params_(params), fs_(sampleRate) {
    stringVoice_.fill(-1);
    keyVoice_.fill(-1);
    for (size_t type = 0; type < body_.size(); ++type) {
        const auto tune = [&](BodyMode& mode, double hz, double q, float gain) {
            const double radius = std::exp(-kPi * hz / (q * fs_));
            mode.b1 = static_cast<float>(2.0 * radius * std::cos(kTwoPi * hz / fs_));
            mode.b2 = static_cast<float>(-radius * radius);
            // Normalised so the Q changes the width and not the height of the peak.
            mode.gain = static_cast<float>((1.0 - radius) * 2.0 * std::sin(kTwoPi * hz / fs_)) * gain;
        };
        const BodyShape& shapeOf = kBodyShapes[type];
        const auto& specs = *shapeOf.spec;
        for (size_t m = 0; m < specs.size(); ++m) {
            const BodySpec& spec = specs[m];
            BodyMode& mode = body_[type][m];
            tune(mode, static_cast<double>(spec.hz * shapeOf.pitch), static_cast<double>(spec.q),
                 spec.gain * (m >= 7 ? shapeOf.highs : 1.0f));
            mode.left = std::sqrt(0.5f * (1.0f - spec.pan));
            mode.right = std::sqrt(0.5f * (1.0f + spec.pan));
        }
        // Dense radiation: unevenly spaced, with unrelated signs and sizes at each ear. The same
        // seed every time, so a guitar keeps its character from one launch to the next.
        Random shape(0x6A0D + type);
        const size_t dense = body_[type].size() - specs.size();
        for (size_t d = 0; d < dense; ++d) {
            const double step = (static_cast<double>(d) + 0.5 + 0.4 * shape.bipolar()) / static_cast<double>(dense);
            const double hz = static_cast<double>(shapeOf.denseLowHz * shapeOf.pitch) *
                              std::pow(static_cast<double>(shapeOf.denseHighHz / shapeOf.denseLowHz), step);
            const auto gain = static_cast<float>(kDenseGain * std::pow(static_cast<double>(shapeOf.denseLowHz) / hz, kDenseTilt)) * shapeOf.highs;
            BodyMode& mode = body_[type][specs.size() + d];
            tune(mode, hz, kDenseQ, gain);
            mode.left = (shape.bipolar() < 0.0f ? -1.0f : 1.0f) * (0.4f + 0.6f * static_cast<float>(shape.uniform()));
            mode.right = (shape.bipolar() < 0.0f ? -1.0f : 1.0f) * (0.4f + 0.6f * static_cast<float>(shape.uniform()));
        }
    }
    tuneOpenStrings(0);
}

bool GuitarInstrument::openStringsInTune() const noexcept {
    return openA4_ == params_.get(ParamId::TuningA4) && openTemperament_ == params_.get(ParamId::Temperament) &&
           openTemperamentKey_ == params_.get(ParamId::TemperamentKey);
}

void GuitarInstrument::tuneOpenStrings(size_t type) noexcept {
    openType_ = type;
    openA4_ = params_.get(ParamId::TuningA4);
    openTemperament_ = params_.get(ParamId::Temperament);
    openTemperamentKey_ = params_.get(ParamId::TemperamentKey);
    const Tuning& tuning = tuningOf(type);
    openZr_.fill(0.0f);
    openZi_.fill(0.0f);
    for (size_t s = 0; s < static_cast<size_t>(kStrings); ++s) {
        for (size_t p = 0; p < kOpenPartials; ++p) {
            const size_t i = s * kOpenPartials + p;
            if (s >= static_cast<size_t>(tuning.count)) {
                openAr_[i] = openAi_[i] = 0.0f;
                continue;
            }
            const double order = static_cast<double>(p + 1);
            // Tuned as the played notes are. `wakeOpenStrings` finds the partials that coincide at
            // that tuning, so strings left at A = 440 were woken by a note and then rang beside
            // it: most of a semitone sharp at A = 415.
            const double hz = tuned(tuning.strings[s].midi) * order;
            const double radius = std::exp(-kLn1000 / (kOpenRingSeconds / std::sqrt(order) * fs_));
            openAr_[i] = static_cast<float>(radius * std::cos(kTwoPi * hz / fs_));
            openAi_[i] = static_cast<float>(radius * std::sin(kTwoPi * hz / fs_));
        }
    }
}

int32_t GuitarInstrument::chooseString(int32_t midi, const std::array<bool, kStrings>& busy, int32_t type) noexcept {
    // Lowest fret first, as a player would, skipping strings a held chord is using.
    const Tuning& tuning = tuningOf(static_cast<size_t>(type));
    int32_t fallback = -1;
    for (int32_t s = tuning.count - 1; s >= 0; --s) {
        const int32_t fret = midi - tuning.strings[static_cast<size_t>(s)].midi;
        if (fret < 0) continue;
        if (fallback < 0) fallback = s;
        if (fret <= tuning.highestFret && !busy[static_cast<size_t>(s)]) return s;
    }
    return fallback >= 0 ? fallback : 0;
}

double GuitarInstrument::tuned(int32_t midi) const noexcept {
    const double cents = temperamentCents(static_cast<int32_t>(params_.get(ParamId::Temperament)),
                                          static_cast<int32_t>(params_.get(ParamId::TemperamentKey)), midi);
    return midiToHz(static_cast<double>(midi), params_.get(ParamId::TuningA4)) * centsToRatio(cents);
}

/** How much of a partial's energy the body takes: high on its resonances, and low between them. */
double GuitarInstrument::bodyPull(double hz) const noexcept {
    const auto type = static_cast<size_t>(params_.get(ParamId::GuitarType)) % kBodyShapes.size();
    double pull = 0.0;
    for (const BodySpec& spec : *kBodyShapes[type].spec) {
        const double centre = static_cast<double>(spec.hz * kBodyShapes[type].pitch);
        const double offset = 2.0 * static_cast<double>(spec.q) * (hz - centre) / centre;
        pull += static_cast<double>(spec.gain) / (1.0 + offset * offset);
    }
    return pull * tuningOf(type).drain;
}

void GuitarInstrument::pluck(Voice& voice, int32_t midi, int32_t string, float velocity) noexcept {
    const Tuning& tuning = tuningOf(static_cast<size_t>(params_.get(ParamId::GuitarType)) % kBodyShapes.size());
    const OpenString& open = tuning.strings[static_cast<size_t>(string)];
    const int32_t fret = std::max(0, midi - open.midi);
    const double length = std::pow(2.0, -static_cast<double>(fret) / 12.0);
    const double hz = tuned(midi);
    const double inharmonicity = open.inharmonicity / (length * length);

    const float strength = std::pow(velocity, params_.get(ParamId::VelocityCurve));
    // A hard pluck stretches the string, so the note starts a little sharp.
    const double stretch = 4.0 * std::pow(static_cast<double>(params_.get(ParamId::GuitarStretch)), 2.0);
    const double glide = centsToRatio(kGlideCents * stretch * open.glide * static_cast<double>(strength * strength)) - 1.0;
    const double position = params_.get(ParamId::GuitarPosition);
    const double touch = params_.get(ParamId::GuitarTouch);
    const double decay = params_.get(ParamId::GuitarDecay);

    // The hand stays where it is on the guitar, so a shorter fretted string is plucked nearer the middle.
    // Bass Tone and Bass Ring act only on the wound strings. At the middle they change nothing.
    const bool wound = open.highLoss > 1.0 || tuning.count < kStrings;
    const double bassTone = wound ? std::pow(2.0, 4.0 * (static_cast<double>(params_.get(ParamId::GuitarBassTone)) - 0.5)) : 1.0;
    const double bassRing = wound ? std::pow(64.0, 0.5 - static_cast<double>(params_.get(ParamId::GuitarBassRing))) : 1.0;
    const double fromBridge = std::min(0.45, (tuning.handNear + tuning.handSpan * position) / length);
    const double pickup = tuning.pickup / length;  // a pickup hears only what moves above it
    // The flesh of a finger or thumb is a wide, soft contact. It rolls the string off it, so the highs
    // barely start, however hard you play. A nail lets go at a point, and hard playing sharpens it.
    const double hardness = touch * (0.6 + 0.8 * static_cast<double>(strength)) + (1.0 - touch);
    const double corner = open.contact * bassTone * kFleshCornerHz * std::pow(kNailCornerHz / kFleshCornerHz, touch) * hardness;
    const double rolloff = 2.0 + 1.4 * (1.0 - touch);

    const double limitHz = std::min(kMaxPartialHz, kMaxModeRatio * fs_);
    int32_t count = 0;
    double total = 0.0;
    const double spread = kPitchSpread * static_cast<double>(noise_.bipolar());
    for (int32_t n = 1; n <= kMaxPartials; ++n) {
        const double order = n;
        const double partial = hz * order * std::sqrt(1.0 + inharmonicity * order * order);
        if (partial >= limitHz) break;
        double shape = std::sin(kPi * order * fromBridge) / order;
        if (pickup > 0.0) shape *= std::sin(kPi * order * pickup);
        const double contact = 1.0 / (1.0 + std::pow(partial / corner, rolloff));
        const auto amplitude = static_cast<float>(shape * contact);
        const double loss = (kAirLoss * tuning.airLoss * std::sqrt(kAirLossHz / partial) + kMaterialLoss * open.materialLoss * bassRing * partial +
                             kHighLoss * open.highLoss * bassRing * partial * partial) / decay;
        const double coupledLoss = kCoupledLoss * loss + kBodyDrain * bodyPull(partial) / decay;

        const auto setMode = [&](size_t i, double modeHz, double rate, float gain) {
            const double radius = std::exp(-rate / fs_);
            // At the wheel's pitch, so a note plucked mid-bend matches those already ringing.
            const double angle = kTwoPi * modeHz * (1.0 + glide) * static_cast<double>(bend_.ratio()) / fs_;
            const bool representable = angle < 2.8;  // a bend can carry a top partial past Nyquist
            voice.ar[i] = representable ? static_cast<float>(radius * std::cos(angle)) : 0.0f;
            voice.ai[i] = representable ? static_cast<float>(radius * std::sin(angle)) : 0.0f;
            voice.zr[i] = 0.0f;  // starts at zero output, so the pluck cannot click
            voice.zi[i] = representable ? gain : 0.0f;
        };
        setMode(static_cast<size_t>(count++), partial, coupledLoss, kCoupledShare * amplitude);
        setMode(static_cast<size_t>(count++), partial * (1.0 + spread), loss, kAlongTopShare * kAlongTopLevel * amplitude);
        total += static_cast<double>(amplitude) * static_cast<double>(amplitude);
    }
    voice.padded = (count + 3) & ~3;
    for (auto i = static_cast<size_t>(count); i < static_cast<size_t>(voice.padded); ++i) {
        voice.ar[i] = voice.ai[i] = voice.zr[i] = voice.zi[i] = 0.0f;
    }

    const auto loudness = static_cast<float>((0.22f + 0.78f * strength) / std::sqrt(std::max(total, 1e-9)));
    for (auto i = 0; i < count; ++i) voice.zi[static_cast<size_t>(i)] *= loudness;

    voice.string = string;
    voice.glide = static_cast<float>(glide);
    voice.touch = kNoiseLevel * params_.get(ParamId::GuitarNoise) * (0.3f + 0.7f * strength) * static_cast<float>(0.25 + touch);
    const float knock = params_.get(ParamId::GuitarKnock);
    voice.thump = 4.0f * knock * knock * (0.2f + 0.8f * strength);
    voice.noiseState = 0.0f;
    voice.damping = 0.0f;
    voice.level = 1.0f;
    voice.held = true;
    voice.active = true;

    wakeOpenStrings(hz, inharmonicity, string, strength);
}

/** The strings not being played answer any partial close to one of their own. */
void GuitarInstrument::wakeOpenStrings(double hz, double inharmonicity, int32_t string, float strength) noexcept {
    const float amount = params_.get(ParamId::GuitarResonance);
    if (amount <= 0.0f) return;
    const Tuning& tuning = tuningOf(openType_);
    for (int32_t s = 0; s < tuning.count; ++s) {
        const auto si = static_cast<size_t>(s);
        if (s == string || stringVoice_[si] >= 0) continue;
        const double openHz = tuned(tuning.strings[si].midi);
        for (int32_t p = 1; p <= kOpenPartials; ++p) {
            const double target = openHz * p;
            for (int32_t n = 1; n <= kWakePartials; ++n) {
                const double partial = hz * n * std::sqrt(1.0 + inharmonicity * n * n);
                const double gap = (partial - target) / kCoincidenceHz;
                if (std::abs(gap) > 2.0) continue;
                const auto weight = static_cast<float>(std::exp(-gap * gap) / (static_cast<double>(n) * p));
                openZi_[si * kOpenPartials + static_cast<size_t>(p - 1)] += kOpenLevel * amount * strength * weight;
            }
        }
    }
}

GuitarInstrument::Voice* GuitarInstrument::freeVoice() noexcept {
    Voice* quietest = nullptr;
    float lowest = 1e9f;
    for (Voice& voice : voices_) {
        if (!voice.active) return &voice;
        // A voice still on its string is never taken while one that has been cut is fading.
        const bool onString = voice.string >= 0 && stringVoice_[static_cast<size_t>(voice.string)] == static_cast<int32_t>(&voice - voices_.data());
        const float score = voice.level + (onString ? 10.0f : 0.0f);
        if (score < lowest) {
            lowest = score;
            quietest = &voice;
        }
    }
    return quietest;
}

void GuitarInstrument::cut(Voice& voice, float seconds) noexcept {
    voice.damping = std::max(voice.damping, 6.9f * static_cast<float>(kBlockSize / fs_) / seconds);
}

/** A finger lifts. An open string has nothing to lift, but a player stops it with the hand. */
void GuitarInstrument::fingerOff(Voice& voice) noexcept {
    voice.held = false;
    cut(voice, params_.get(ParamId::GuitarStop));
}

void GuitarInstrument::noteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);

    const auto type = static_cast<size_t>(params_.get(ParamId::GuitarType)) % kBodyShapes.size();
    if (type != openType_ || !openStringsInTune()) tuneOpenStrings(type);
    const Tuning& tuning = tuningOf(type);

    // It has no notes outside its range, so they sound in the nearest octave it has.
    int32_t midi = key + 21;
    while (midi < tuning.lowest) midi += 12;
    while (midi > tuning.highest) midi -= 12;

    std::array<bool, kStrings> busy{};
    for (size_t s = 0; s < busy.size(); ++s) {
        const int32_t index = stringVoice_[s];
        busy[s] = index >= 0 && voices_[static_cast<size_t>(index)].active && voices_[static_cast<size_t>(index)].held;
    }
    const int32_t string = chooseString(midi, busy, static_cast<int32_t>(type));
    const auto s = static_cast<size_t>(string);

    if (stringVoice_[s] >= 0) {
        Voice& previous = voices_[static_cast<size_t>(stringVoice_[s])];
        if (previous.active) cut(previous, kCutSeconds);
        stringVoice_[s] = -1;
    }
    Voice* voice = freeVoice();
    if (voice == nullptr) return;
    if (voice->active && voice->string >= 0) {
        const auto owner = static_cast<size_t>(voice->string);
        if (stringVoice_[owner] == static_cast<int32_t>(voice - voices_.data())) stringVoice_[owner] = -1;
    }
    if (voice->key >= 0 && keyVoice_[static_cast<size_t>(voice->key)] == static_cast<int32_t>(voice - voices_.data())) {
        keyVoice_[static_cast<size_t>(voice->key)] = -1;
    }

    keyHeld_[k] = true;
    voice->key = key;
    pluck(*voice, midi, string, std::clamp(velocity, 0.0f, 1.0f));
    const auto index = static_cast<int32_t>(voice - voices_.data());
    stringVoice_[s] = index;
    keyVoice_[k] = index;
}

void GuitarInstrument::noteOff(int32_t key) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    keyHeld_[k] = false;
    if (pedal_ >= kPedalDown || keyVoice_[k] < 0) return;
    Voice& voice = voices_[static_cast<size_t>(keyVoice_[k])];
    if (voice.active && voice.key == key) fingerOff(voice);
}

void GuitarInstrument::setPedal(Pedal pedal, float value) noexcept {
    if (pedal != Pedal::Sustain) return;
    pedal_ = value;
    if (value >= kPedalDown) return;
    for (Voice& voice : voices_) {
        if (voice.active && voice.held && voice.key >= 0 && !keyHeld_[static_cast<size_t>(voice.key)]) fingerOff(voice);
    }
}

void GuitarInstrument::allNotesOff() noexcept {
    keyHeld_.fill(false);
    pedal_ = 0.0f;
    for (Voice& voice : voices_) {
        voice.held = false;
        cut(voice, kCutSeconds * 2.0f);
    }
}

int32_t GuitarInstrument::shedVoices(int32_t count) noexcept {
    int32_t shed = 0;
    while (shed < count) {
        Voice* quietest = nullptr;
        float lowest = 1e9f;
        for (Voice& voice : voices_) {
            if (!voice.active || voice.damping > 0.0f) continue;
            if (voice.level < lowest) {
                lowest = voice.level;
                quietest = &voice;
            }
        }
        if (quietest == nullptr) break;
        cut(*quietest, kCutSeconds);
        ++shed;
    }
    return shed;
}

void GuitarInstrument::render(float* left, float* right) noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    std::fill_n(left, B, 0.0f);
    std::fill_n(right, B, 0.0f);

    const auto rate = static_cast<float>(fs_);
    const float blockSeconds = static_cast<float>(kBlockSize) / rate;
    const float glideDecay = std::exp(-blockSeconds / kGlideSeconds);
    const float touchDecay = std::exp(-1.0f / (kTouchSeconds * rate));
    const float thumpDecay = std::exp(-1.0f / (kThumpSeconds * rate));
    const float noiseFilter = 1.0f - std::exp(-static_cast<float>(kTwoPi) * 2500.0f / rate);

    alignas(64) std::array<float, kBlockSize> force{};
    int32_t active = 0;
    const float bendRatio = bend_.step(std::exp(-blockSeconds / BendGlide::kSeconds));
    for (Voice& voice : voices_) {
        if (!voice.active) continue;
        bendPoles(voice.ar.data(), voice.ai.data(), voice.padded, bendRatio);
        alignas(64) std::array<float, kBlockSize> output{};
        const ModeBankView bank{voice.zr.data(), voice.zi.data(), voice.ar.data(), voice.ai.data(),
                                kNoInput, kNoInput, voice.padded};
        renderModes(bank, nullptr, output.data(), kBlockSize);

        // A stretched string settles back to pitch: turn every mode by a little less each block.
        if (voice.glide > 3e-5f) {
            const float step = voice.glide * (glideDecay - 1.0f);
            for (auto m = 0; m < voice.padded; ++m) {
                const auto i = static_cast<size_t>(m);
                const float angle = std::atan2(voice.ai[i], voice.ar[i]);
                const float ar = voice.ar[i];
                voice.ar[i] = ar - voice.ai[i] * angle * step;
                voice.ai[i] += ar * angle * step;
            }
            voice.glide *= glideDecay;
        }

        if (voice.touch > 1e-5f || voice.thump > 1e-5f) {
            for (size_t n = 0; n < B; ++n) {
                voice.noiseState += noiseFilter * (noise_.bipolar() - voice.noiseState);
                output[n] += 0.5f * voice.touch * voice.noiseState + kThumpLevel * voice.thump;
                voice.touch *= touchDecay;
                voice.thump *= thumpDecay;
            }
        }

        float peak = 0.0f;
        for (size_t n = 0; n < B; ++n) {
            peak = std::max(peak, std::abs(output[n]));
            force[n] += output[n];
        }
        voice.level = peak;
        if (voice.damping > 0.0f) applyModeDamping(voice.zr.data(), voice.zi.data(), nullptr, voice.damping, voice.padded);
        if (peak < kSilent && modeEnergy(voice.zr.data(), voice.zi.data(), voice.padded) < kSilent * kSilent) {
            const auto index = static_cast<int32_t>(&voice - voices_.data());
            if (voice.string >= 0 && stringVoice_[static_cast<size_t>(voice.string)] == index) {
                stringVoice_[static_cast<size_t>(voice.string)] = -1;
            }
            voice.active = false;
            voice.held = false;
            continue;
        }
        ++active;
    }

    const ModeBankView open{openZr_.data(), openZi_.data(), openAr_.data(), openAi_.data(), kNoInput, kNoInput, (kOpenModes + 3) & ~3};
    renderModes(open, nullptr, force.data(), kBlockSize);
    activeVoices_ = active;

    // An amp pushed past clean. Skipped at zero, so every other guitar is left exactly as it was.
    if (const float drive = params_.get(ParamId::GuitarDrive); drive > 0.0f) {
        const float gain = 1.0f + 40.0f * drive * drive;
        const float makeUp = std::pow(gain, -0.3f);
        for (float& x : force) x = makeUp * std::tanh(gain * x);
    }

    // The body: parallel resonances, plus the broad radiation of the top above them.
    const auto type = static_cast<size_t>(params_.get(ParamId::GuitarType)) % body_.size();
    const float bodyAmount = params_.get(ParamId::GuitarBody);
    const float mic = params_.get(ParamId::GuitarMic);
    const float air = std::pow(2.0f, 3.0f * (params_.get(ParamId::GuitarAir) - 0.5f));
    const float airCoef = 1.0f - std::exp(-static_cast<float>(kTwoPi) * kAirCornerHz / rate);
    const BodyShape& shape = kBodyShapes[type];
    const float bassCoef = 1.0f - std::exp(-static_cast<float>(kTwoPi) * shape.bassHz / rate);
    const float gain = kOutputGain * tuningOf(type).gain;
    float peak = 0.0f;
    for (size_t n = 0; n < B; ++n) {
        const float x = force[n];
        float l = 0.0f, r = 0.0f;
        for (size_t m = 0; m < kLowBodyModes; ++m) {
            const BodyMode& mode = body_[type][m];
            std::array<float, 2>& state = bodyState_[m];
            const float y = mode.gain * x + mode.b1 * state[0] + mode.b2 * state[1];
            state[1] = state[0];
            state[0] = y;
            l += y * mode.left;
            r += y * mode.right;
        }
        float highLeft = 0.0f, highRight = 0.0f;
        for (size_t m = kLowBodyModes; m < kBodyModes; ++m) {
            const BodyMode& mode = body_[type][m];
            std::array<float, 2>& state = bodyState_[m];
            const float y = mode.gain * x + mode.b1 * state[0] + mode.b2 * state[1];
            state[1] = state[0];
            state[0] = y;
            highLeft += y * mode.left;
            highRight += y * mode.right;
        }
        l = bodyAmount * l + air * highLeft;  // Body is the box, and Air is the top above it.
        r = bodyAmount * r + air * highRight;
        bassLow_ += bassCoef * (force[n] - bassLow_);
        const float bass = shape.bassLevel * bodyAmount * bassLow_;  // the box moving as a whole
        airLow_[0] += airCoef * (l + bass - airLow_[0]);
        airLow_[1] += airCoef * (r + bass - airLow_[1]);
        const float piezo = shape.piezoLevel * force[n];
        const float outLeft = gain * (mic * airLow_[0] + (1.0f - mic) * piezo);
        const float outRight = gain * (mic * airLow_[1] + (1.0f - mic) * piezo);
        left[n] = outLeft;
        right[n] = outRight;
        peak = std::max({peak, std::abs(outLeft), std::abs(outRight)});
    }
    bodyLevel_ = std::max(peak, bodyLevel_ * 0.9f);
}

float GuitarInstrument::keyLevel(int32_t key) const noexcept {
    if (key < 0 || key >= kNumKeys) return 0.0f;
    const int32_t index = keyVoice_[static_cast<size_t>(key)];
    if (index < 0) return 0.0f;
    const Voice& voice = voices_[static_cast<size_t>(index)];
    return voice.active && voice.key == key ? std::min(1.0f, std::sqrt(voice.level)) : 0.0f;
}

}  // namespace hk

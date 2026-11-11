/**
 * @file ModalInstrument.cpp
 * @brief Mode tables, the strike, and the mode bank.
 */
#include "instruments/modal/ModalInstrument.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"
#include "model/Temperament.h"

namespace hk {
namespace {

constexpr float kOutputGain = 0.22f;       ///< Sets the library level (preset_levels.py).
constexpr float kSilent = 2e-5f;
constexpr float kPedalDown = 0.5f;
constexpr float kNoiseDecaySeconds = 0.0025f;
constexpr float kStealSeconds = 0.012f;
constexpr double kMaxModeRatio = 0.45;     ///< Modes above this share of the sample rate are left out.
constexpr double kReferenceMidi = 60.0;
constexpr double kOctavesPerDecayHalving = 2.0;  ///< Higher notes ring for less time.

/** A bar or bell: mode frequencies relative to the note, and how strongly each one sounds. */
struct Model {
    std::array<float, 8> ratio{};
    std::array<float, 8> amplitude{};
    int32_t modes = 0;
    bool isString = false;
    float inharmonicity = 0.0f;   ///< Strings: B in f_n = n f0 sqrt(1 + B n^2).
    float detuneCents = 0.0f;     ///< Strings: split of the two strings of a course.
    float seconds = 2.0f;         ///< T60 of the first mode, at middle C.
    float highLoss = 0.2f;        ///< How much faster each higher mode dies.
    float hardness = 1.0f;        ///< Multiplies the mallet's corner frequency.
    float stopSeconds = 0.08f;    ///< Time for a damper to stop the note.
    bool dampsOnRelease = true;   ///< False for instruments with no damper.
};

/**
 * In the order of the Type control. Bar ratios are the standard published ones for tuned and free
 * bars. Decay times are typical values, not measurements of one instrument.
 */
constexpr std::array<Model, 11> kModels = {{
    // Vibraphone: aluminium bars undercut to 1:4:10.
    {{1.0f, 4.0f, 10.0f}, {1.0f, 0.22f, 0.05f}, 3, false, 0, 0, 7.0f, 0.3f, 0.7f, 0.05f, true},
    // Marimba: rosewood, 1:4:9.2 or so, short and dark.
    {{1.0f, 3.92f, 9.2f}, {1.0f, 0.28f, 0.06f}, 3, false, 0, 0, 1.1f, 1.2f, 0.5f, 0.1f, false},
    // Xylophone: tuned to 1:3:6, hard and dry.
    {{1.0f, 3.0f, 6.0f, 9.1f}, {1.0f, 0.5f, 0.2f, 0.08f}, 4, false, 0, 0, 0.6f, 1.2f, 1.6f, 0.08f, false},
    // Glockenspiel: steel free bars, 1:2.76:5.40:8.93.
    {{1.0f, 2.76f, 5.4f, 8.93f}, {1.0f, 0.35f, 0.18f, 0.08f}, 4, false, 0, 0, 3.5f, 0.5f, 2.0f, 0.1f, false},
    // Celesta: steel bars over resonators, struck by felt.
    {{1.0f, 3.9f, 9.6f}, {1.0f, 0.2f, 0.04f}, 3, false, 0, 0, 2.2f, 0.7f, 0.6f, 0.12f, true},
    // Kalimba: a tine clamped at one end, 1:6.27:17.55.
    {{1.0f, 6.27f, 17.55f}, {1.0f, 0.3f, 0.08f}, 3, false, 0, 0, 2.2f, 1.5f, 1.0f, 0.2f, false},
    // Tubular bell: a tube's stretched series.
    {{1.0f, 2.02f, 3.01f, 4.22f, 5.42f, 6.81f, 8.21f}, {0.6f, 1.0f, 0.8f, 0.7f, 0.45f, 0.3f, 0.2f}, 7, false, 0, 0, 8.0f, 0.25f, 1.4f, 0.3f, true},
    // Harp: gut and wire, plucked, undamped.
    {{}, {}, 12, true, 0.00015f, 0, 5.0f, 0.5f, 1.0f, 0.3f, false},
    // Clavinet: a tangent on a short string, and a hard stop when the key comes up.
    {{}, {}, 16, true, 0.0008f, 0, 2.0f, 0.15f, 3.0f, 0.02f, true},
    // Dulcimer: a pair of strings per course, hit with light hammers.
    {{}, {}, 8, true, 0.0003f, 4.0f, 3.5f, 0.4f, 1.6f, 0.3f, false},
    // Cimbalom: the same with heavier strings and a damper.
    {{}, {}, 8, true, 0.0005f, 6.0f, 4.0f, 0.35f, 1.2f, 0.12f, true},
}};

}  // namespace

ModalInstrument::ModalInstrument(const ParameterStore& params, double sampleRate) : params_(params), fs_(sampleRate) {}

void ModalInstrument::strike(Voice& voice, int32_t key, float velocity) noexcept {
    const Model& model = kModels[static_cast<size_t>(params_.get(ParamId::ModalType)) % kModels.size()];
    const int32_t midi = key + 21;
    const double cents = temperamentCents(static_cast<int32_t>(params_.get(ParamId::Temperament)),
                                          static_cast<int32_t>(params_.get(ParamId::TemperamentKey)), midi);
    // At the wheel's pitch, so a note struck mid-bend matches those already ringing.
    const double hz = midiToHz(static_cast<double>(midi), params_.get(ParamId::TuningA4)) * centsToRatio(cents) *
                      static_cast<double>(bend_.ratio());

    const float hardness = params_.get(ParamId::ModalHardness);
    const float position = params_.get(ParamId::ModalPosition);
    const float body = params_.get(ParamId::ModalBody);
    const auto decayScale = static_cast<double>(params_.get(ParamId::ModalDecay)) *
                            std::pow(0.5, (static_cast<double>(midi) - kReferenceMidi) / (12.0 * kOctavesPerDecayHalving));
    const float strength = std::pow(velocity, params_.get(ParamId::VelocityCurve));

    // A soft mallet stays on the bar for longer, and that low-passes the blow. Harder playing
    // compresses the felt or rubber, so it brightens the same way.
    const auto corner = static_cast<double>(model.hardness * 400.0f *
                                            std::pow(30.0f, hardness) * (0.4f + 1.6f * strength));

    const bool fresh = !voice.active;
    int32_t count = 0;
    double total = 0.0;
    std::array<float, kMaxModes> blow{};  // what this blow gives each mode, before its loudness
    const auto addMode = [&](double ratio, float amplitude, double secondsScale) {
        const double modeHz = hz * ratio;
        if (modeHz >= kMaxModeRatio * fs_ || count >= kMaxModes) return;
        const double contact = 1.0 / (1.0 + std::pow(modeHz / corner, 2.0));
        const auto gain = static_cast<float>(amplitude * contact);
        const double seconds = std::max(0.02, model.seconds * decayScale * secondsScale);
        const double radius = std::exp(-kLn1000 / (seconds * fs_));
        const double angle = kTwoPi * modeHz / fs_;
        const auto i = static_cast<size_t>(count);
        voice.cosine[i] = static_cast<float>(radius * std::cos(angle));
        voice.sine[i] = static_cast<float>(radius * std::sin(angle));
        if (fresh) {
            voice.re[i] = gain;
            voice.im[i] = 0.0f;
        }
        blow[i] = gain;
        total += gain * gain;
        ++count;
    };

    if (model.isString) {
        // Plucked or struck at `pluck` of the length: that point cannot move in the harmonics with
        // a node there, so they go missing.
        const double pluck = 0.06 + 0.44 * position;
        const int32_t harmonics = model.detuneCents > 0.0f ? model.modes : model.modes;
        const double split = std::pow(2.0, model.detuneCents / 2400.0);
        for (int32_t n = 1; n <= harmonics; ++n) {
            const double order = n;
            const double ratio = order * std::sqrt(1.0 + model.inharmonicity * order * order);
            const auto shape = static_cast<float>(std::abs(std::sin(kPi * order * pluck)) / order);
            const double seconds = 1.0 / (1.0 + model.highLoss * (order - 1.0));
            if (model.detuneCents > 0.0f) {
                addMode(ratio * split, shape, seconds);
                addMode(ratio / split, shape, seconds);
            } else {
                addMode(ratio, shape, seconds);
            }
        }
    } else {
        // Striking a bar towards its end brings up the upper modes; in the middle leaves them out.
        const float tilt = 0.4f + 1.2f * position;
        for (int32_t m = 0; m < model.modes; ++m) {
            const auto index = static_cast<size_t>(m);
            const double ratio = model.ratio[index];
            const float amplitude = model.amplitude[index] * (m == 0 ? 0.6f + 0.8f * body : tilt);
            const double seconds = 1.0 / (1.0 + model.highLoss * (ratio - 1.0));
            addMode(ratio, amplitude, seconds * (m == 0 ? 0.6 + 0.8 * body : 1.0));
        }
    }
    voice.modes = fresh ? count : std::max(voice.modes, count);

    const auto loudness = static_cast<float>(0.3f + 0.7f * strength) / static_cast<float>(std::sqrt(std::max(total, 1e-9)));
    if (fresh) {
        for (int32_t i = 0; i < count; ++i) voice.re[static_cast<size_t>(i)] *= loudness;
    } else {
        // A second blow on a ringing bar adds to it, at the loudness of its own velocity. Added
        // without that, every repeat landed at the full, unnormalised strength of the model:
        // a soft note played twice was far louder the second time.
        for (int32_t i = 0; i < count; ++i) voice.re[static_cast<size_t>(i)] += blow[static_cast<size_t>(i)] * loudness;
    }
    const float pan = std::clamp((static_cast<float>(midi) - 64.5f) / 60.0f, -1.0f, 1.0f);
    voice.left = kOutputGain * std::sqrt(0.5f * (1.0f - pan));
    voice.right = kOutputGain * std::sqrt(0.5f * (1.0f + pan));
    voice.noise = params_.get(ParamId::ModalNoise) * (0.2f + 0.8f * strength) * std::sqrt(hardness + 0.05f);
    voice.damping = 1.0f;
    voice.level = 1.0f;
    voice.held = true;
    voice.active = true;
}

void ModalInstrument::release(Voice& voice) noexcept {
    voice.held = false;
    const Model& model = kModels[static_cast<size_t>(params_.get(ParamId::ModalType)) % kModels.size()];
    const float amount = params_.get(ParamId::ModalDamping);
    if (!model.dampsOnRelease || amount <= 0.0f) return;
    const float seconds = model.stopSeconds / amount;
    voice.damping = std::exp(-6.9f * static_cast<float>(kBlockSize / fs_) / seconds);
}

void ModalInstrument::noteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    keyHeld_[k] = true;
    strike(voices_[k], key, std::clamp(velocity, 0.0f, 1.0f));
    limitVoices();
}

void ModalInstrument::noteOff(int32_t key) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    keyHeld_[k] = false;
    if (pedal_ < kPedalDown && voices_[k].active) release(voices_[k]);
}

void ModalInstrument::setPedal(Pedal pedal, float value) noexcept {
    if (pedal != Pedal::Sustain) return;
    pedal_ = value;
    if (value >= kPedalDown) return;
    for (size_t k = 0; k < voices_.size(); ++k) {
        if (voices_[k].active && !keyHeld_[k]) release(voices_[k]);
    }
}

void ModalInstrument::allNotesOff() noexcept {
    keyHeld_.fill(false);
    pedal_ = 0.0f;
    const float fast = stealDamping();
    for (Voice& voice : voices_) {
        voice.held = false;
        voice.damping = fast;
    }
}

float ModalInstrument::stealDamping() const noexcept {
    return std::exp(-6.9f * static_cast<float>(kBlockSize / fs_) / kStealSeconds);
}

int32_t ModalInstrument::shedVoices(int32_t count) noexcept {
    const float fast = stealDamping();
    int32_t shed = 0;
    while (shed < count) {
        Voice* quietest = nullptr;
        float lowest = 1e9f;
        for (size_t k = 0; k < voices_.size(); ++k) {
            Voice& voice = voices_[k];
            if (!voice.active || voice.damping <= fast) continue;
            const float score = voice.level + (keyHeld_[k] ? 10.0f : 0.0f);
            if (score < lowest) {
                lowest = score;
                quietest = &voice;
            }
        }
        if (quietest == nullptr) break;
        quietest->damping = fast;
        ++shed;
    }
    return shed;
}

int32_t ModalInstrument::limitVoices() noexcept {
    const auto limit = static_cast<int32_t>(params_.get(ParamId::Polyphony));
    // A voice already taken is on its way out, though it stays active for the few milliseconds of
    // its fade. Counted, each note of a chord would see the ones stolen for the notes before it
    // and take as many again: four notes at the limit took ten voices, some of them their own.
    const float fast = stealDamping();
    int32_t count = 0;
    for (const Voice& voice : voices_) count += voice.active && voice.damping > fast ? 1 : 0;
    return count > limit ? shedVoices(count - limit) : 0;
}

void ModalInstrument::render(float* left, float* right) noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    std::fill_n(left, B, 0.0f);
    std::fill_n(right, B, 0.0f);

    // Vibraphone discs: a slow rise and fall of level, and the sound moves across the room with it.
    const float depth = params_.get(ParamId::ModalTremolo);
    float gainLeft = 1.0f, gainRight = 1.0f;
    if (depth > 0.0f) {
        tremoloPhase_ += kTwoPi * params_.get(ParamId::ModalTremoloRate) * kBlockSize / fs_;
        if (tremoloPhase_ > kTwoPi) tremoloPhase_ -= kTwoPi;
        gainLeft = 1.0f - 0.5f * depth * (1.0f + static_cast<float>(std::sin(tremoloPhase_)));
        gainRight = 1.0f - 0.5f * depth * (1.0f + static_cast<float>(std::sin(tremoloPhase_ + 0.5)));
    }

    const float noiseDecay = std::exp(-1.0f / (kNoiseDecaySeconds * static_cast<float>(fs_)));
    int32_t active = 0;
    const float bendRatio = bend_.step(std::exp(-static_cast<float>(kBlockSize / fs_) / BendGlide::kSeconds));
    for (Voice& voice : voices_) {
        if (!voice.active) continue;
        bendPoles(voice.cosine.data(), voice.sine.data(), voice.modes, bendRatio);
        std::array<float, kBlockSize> output{};
        const auto modes = static_cast<size_t>(voice.modes);
        for (size_t m = 0; m < modes; ++m) {
            float re = voice.re[m], im = voice.im[m];
            const float c = voice.cosine[m], s = voice.sine[m];
            for (size_t n = 0; n < B; ++n) {
                const float nextRe = c * re - s * im;
                im = s * re + c * im;
                re = nextRe;
                output[n] += im;
            }
            voice.re[m] = re * voice.damping;
            voice.im[m] = im * voice.damping;
        }
        if (voice.noise > 1e-5f) {
            float noise = voice.noise;
            for (size_t n = 0; n < B; ++n) {
                output[n] += noise * noise_.bipolar() * 0.25f;
                noise *= noiseDecay;
            }
            voice.noise = noise;
        }
        float peak = 0.0f;
        for (size_t n = 0; n < B; ++n) {
            peak = std::max(peak, std::abs(output[n]));
            left[n] += output[n] * voice.left * gainLeft;
            right[n] += output[n] * voice.right * gainRight;
        }
        voice.level = peak;
        if (peak < kSilent && voice.noise <= 1e-5f) {
            float energy = 0.0f;
            for (size_t m = 0; m < modes; ++m) energy += voice.re[m] * voice.re[m] + voice.im[m] * voice.im[m];
            if (energy < kSilent * kSilent) {
                voice = Voice{};
                continue;
            }
        }
        ++active;
    }
    activeVoices_ = active;
}

float ModalInstrument::keyLevel(int32_t key) const noexcept {
    if (key < 0 || key >= kNumKeys) return 0.0f;
    return std::min(1.0f, std::sqrt(voices_[static_cast<size_t>(key)].level));
}

}  // namespace hk

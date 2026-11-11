/**
 * @file TonewheelOrgan.cpp
 * @brief Tonewheel organ instrument implementation.
 */
#include "instruments/organ/TonewheelOrgan.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {
constexpr int32_t kTransistor = 1, kPipe = 2;
constexpr float kTransistorAttackSec = 0.0015f;  ///< Electronic keying: instant, without a click.
constexpr float kPipeSpeechSec = 0.035f;         ///< A pipe takes tens of milliseconds to speak.
constexpr double kChiffSec = 0.012;              ///< The breath of air as a pipe starts.

/** Semitone offset of each drawbar's harmonic from the 8' fundamental. */
constexpr int32_t kBarOffset[9] = {-12, 7, 0, 12, 19, 24, 28, 31, 36};
constexpr int32_t kFirstManualMidi = 36;  ///< C2
constexpr int32_t kWheelOfManualC2 = 12;  ///< 0-based wheel index of C2 (65.4 Hz) on the 8' busbar.
constexpr float kOutputGain = 0.075f;      ///< Level into the preamp (sets how hard the drive works).
constexpr float kPostGain = 0.3f;          ///< After the preamp: organs sustain, so they sit lower than a struck chord.
constexpr float kPercNormal = 0.9f, kPercSoft = 0.45f;
constexpr double kPercFastT60 = 0.35, kPercSlowT60 = 1.5;
constexpr double kMaxBounceMs = 3.0;

/** Drawbar position 0..8 -> amplitude (each step ~3 dB, 0 = off). */
inline float drawbarGain(float position) noexcept {
    const float p = std::round(std::clamp(position, 0.0f, 8.0f));
    return p <= 0.0f ? 0.0f : std::pow(10.0f, -3.0f * (8.0f - p) / 20.0f);
}

}  // namespace

int32_t TonewheelOrgan::manualKey(int32_t key) noexcept {
    int32_t k = key + 21 - kFirstManualMidi;
    while (k < 0) k += 12;
    while (k >= kManualKeys) k -= 12;
    return k;
}

int32_t TonewheelOrgan::wheelFor(int32_t k, int32_t bar) noexcept {
    int32_t w = kWheelOfManualC2 + k + kBarOffset[bar];
    while (w >= ToneGenerator::kWheels) w -= 12;  // foldback at the top of the generator
    while (w < 0) w += 12;
    return w;
}

TonewheelOrgan::TonewheelOrgan(const ParameterStore& params, double sampleRate) : params_(params), fs_(sampleRate) {
    currentA4_ = params.get(ParamId::TuningA4);
    generator_.prepare(sampleRate, currentA4_);
    vibrato_.prepare(sampleRate);
    rotary_.prepare(sampleRate);
    clickFilter_.setBandpass(3200.0, 0.7, sampleRate);
    drive_.setTime(0.03, sampleRate);
    expression_.setTime(0.02, sampleRate);
    expression_.snap(1.0f);
    drive_.snap(1.0f);
    mono_.resize(kBlockSize);
}

// ---------------------------------------------------------------------------------------------
// Keys and contacts
// ---------------------------------------------------------------------------------------------

void TonewheelOrgan::scheduleContacts(int32_t k, bool close) noexcept {
    // Each of the nine contacts closes at its own moment; with click enabled they also bounce
    // (close, open briefly, close again) — the source of the key click.
    for (int32_t bar = 0; bar < kDrawbars; ++bar) {
        const auto t = now_ + static_cast<int64_t>(rng_.uniform() * kMaxBounceMs * 1e-3 * fs_);
        auto push = [&](int64_t when, bool c, bool bouncing) {
            if (contactCount_ < static_cast<int32_t>(contacts_.size())) {
                contacts_[static_cast<size_t>(contactCount_++)] = {when, static_cast<int16_t>(k),
                                                                   static_cast<int8_t>(bar), c, bouncing};
            }
        };
        push(t, close, false);
        if (close && clickLevel_ > 0.3f && rng_.uniform() < clickLevel_) {
            const auto bounce = static_cast<int64_t>((0.1 + 0.3 * rng_.uniform()) * 1e-3 * fs_);
            push(t + bounce, false, true);
            push(t + 2 * bounce, true, false);
        }
    }
}

void TonewheelOrgan::applyContact(const Contact& c) noexcept {
    auto& state = contact_[static_cast<size_t>(c.key)][static_cast<size_t>(c.bar)];
    // Each contact changes at its own moment, up to a few milliseconds after the key moved, so the
    // key may have moved again by then. A closing contact only counts if the key is still down, and
    // the opening of a release only if it is still up: a key pressed again at once (a repeated
    // note in a sequence ends and starts on the same sample) would otherwise have the contacts
    // whose opening came last left open under a held key, and lose those drawbars. The opening
    // in a bounce is the contact itself chattering under a held key, so it always counts.
    const bool down = keyCount_[static_cast<size_t>(c.key)] > 0;
    if (!c.close && !c.bounce && down) return;
    const bool close = c.close && down;
    if (state == close) return;
    state = close;
    gainsDirty_ = true;
    clickEnv_ += clickLevel_ * 0.06f * (barLevel_[static_cast<size_t>(c.bar)] + 0.2f);
}

void TonewheelOrgan::noteOn(int32_t key, float /*velocity*/) noexcept {
    if (key < 0 || key >= kNumKeys || held88_[static_cast<size_t>(key)]) return;
    held88_[static_cast<size_t>(key)] = true;
    const int32_t k = manualKey(key);
    // Single-trigger percussion: fires only when this is the first key after all were released.
    if (heldCount_ == 0 && percArmed_) percEnv_ = 1.0f;
    percArmed_ = false;
    ++heldCount_;
    if (keyCount_[static_cast<size_t>(k)]++ == 0) scheduleContacts(k, true);
    gainsDirty_ = true;
    silentBlocks_ = 0;
}

void TonewheelOrgan::noteOff(int32_t key) noexcept {
    if (key < 0 || key >= kNumKeys || !held88_[static_cast<size_t>(key)]) return;
    held88_[static_cast<size_t>(key)] = false;
    const int32_t k = manualKey(key);
    heldCount_ = std::max(0, heldCount_ - 1);
    if (heldCount_ == 0) percArmed_ = true;
    if (--keyCount_[static_cast<size_t>(k)] <= 0) {
        keyCount_[static_cast<size_t>(k)] = 0;
        scheduleContacts(k, false);
    }
    gainsDirty_ = true;
}

void TonewheelOrgan::allNotesOff() noexcept {
    for (int32_t key = 0; key < kNumKeys; ++key) {
        if (held88_[static_cast<size_t>(key)]) noteOff(key);
    }
}

// ---------------------------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------------------------

void TonewheelOrgan::readSettings() noexcept {
    static constexpr ParamId kBars[9] = {ParamId::Drawbar16, ParamId::Drawbar513, ParamId::Drawbar8,
                                         ParamId::Drawbar4,  ParamId::Drawbar223, ParamId::Drawbar2,
                                         ParamId::Drawbar135, ParamId::Drawbar113, ParamId::Drawbar1};
    const bool percOn = params_.get(ParamId::PercOn) >= 0.5f;
    for (size_t b = 0; b < 9; ++b) {
        // With percussion on, the 1' busbar is taken over by the percussion circuit.
        const float level = (b == 8 && percOn) ? 0.0f : drawbarGain(params_.get(kBars[b]));
        if (level != barLevel_[b]) {
            barLevel_[b] = level;
            gainsDirty_ = true;
        }
    }
    organType_ = static_cast<int32_t>(params_.get(ParamId::OrganType));
    generator_.setType(organType_);
    // Transistors switch electronically, so they have no contacts to click. On a pipe, the same
    // control is the chiff of air starting to speak.
    clickLevel_ = organType_ == kTransistor ? 0.0f : params_.get(ParamId::KeyClick);
    leakLevel_ = 0.0025f * params_.get(ParamId::Leakage);

    bend_.step(std::exp(-static_cast<float>(kBlockSize / fs_) / BendGlide::kSeconds));
    const float a4 = params_.get(ParamId::TuningA4) * bend_.ratio();
    if (a4 != currentA4_) {
        currentA4_ = a4;
        generator_.setTuning(a4);
    }
    const float tone = params_.get(ParamId::OrganTone);
    if (tone != currentTone_) {
        currentTone_ = tone;
        toneFilter_.setCutoff(2200.0 * std::pow(6.0, tone), fs_);
    }
    const float drive = params_.get(ParamId::OrganDrive);
    drive_.setTarget(1.0f + 30.0f * drive * drive);
    vibrato_.setMode(static_cast<int32_t>(params_.get(ParamId::VibratoMode) + 0.5f));

    RotarySettings r;
    r.speed = static_cast<int32_t>(params_.get(ParamId::RotarySpeed) + 0.5f);
    r.mix = params_.get(ParamId::RotaryMix);
    r.balance = params_.get(ParamId::RotaryBalance);
    r.micDistance = params_.get(ParamId::RotaryMicDistance);
    r.width = params_.get(ParamId::StereoWidth);
    rotary_.setSettings(r);
}

void TonewheelOrgan::rebuildGains() noexcept {
    target_.fill(0.0f);
    percGain_.fill(0.0f);
    const bool percOn = params_.get(ParamId::PercOn) >= 0.5f;
    const int32_t percBar = params_.get(ParamId::PercHarmonic) >= 0.5f ? 4 : 3;  // 2 2/3' or 4'
    const float percLevel = params_.get(ParamId::PercVolume) >= 0.5f ? kPercSoft : kPercNormal;
    const float crosstalk = 0.02f * params_.get(ParamId::Leakage);

    for (int32_t k = 0; k < kManualKeys; ++k) {
        for (int32_t b = 0; b < kDrawbars; ++b) {
            if (!contact_[static_cast<size_t>(k)][static_cast<size_t>(b)]) continue;
            const int32_t w = wheelFor(k, b);
            const float level = barLevel_[static_cast<size_t>(b)];
            target_[static_cast<size_t>(w)] += level;
            // Crosstalk: a trace of the wheels an octave away on the same busbar.
            if (w + 12 < ToneGenerator::kWheels) target_[static_cast<size_t>(w + 12)] += crosstalk * level;
            if (w - 12 >= 0) target_[static_cast<size_t>(w - 12)] += crosstalk * level;
        }
        if (percOn && keyCount_[static_cast<size_t>(k)] > 0) {
            percGain_[static_cast<size_t>(wheelFor(k, percBar))] += percLevel;
        }
    }
    gainsDirty_ = false;
}

void TonewheelOrgan::render(float* left, float* right) noexcept {
    readSettings();

    // Click softness: an abrupt contact (click 1) vs. a few-millisecond fade (click 0).
    float smoothSec = 0.004f * (1.0f - clickLevel_) + 0.00005f;
    if (organType_ == kTransistor) smoothSec = kTransistorAttackSec;
    if (organType_ == kPipe) smoothSec = kPipeSpeechSec;
    const float smooth = 1.0f - std::exp(-1.0f / (smoothSec * static_cast<float>(fs_)));
    const bool slowPerc = params_.get(ParamId::PercDecay) >= 0.5f;
    const float percDecay = static_cast<float>(std::exp(-kLn1000 / ((slowPerc ? kPercSlowT60 : kPercFastT60) * fs_)));
    const double clickSec = organType_ == kPipe ? kChiffSec : 0.0015;
    const float clickDecay = static_cast<float>(std::exp(-1.0 / (clickSec * fs_)));
    const float leakTarget = heldCount_ > 0 ? 1.0f : 0.0f;
    leakEnv_ += (leakTarget - leakEnv_) * (leakTarget > leakEnv_ ? 0.2f : 0.01f);
    const float leak = leakLevel_ * leakEnv_;

    for (int32_t n = 0; n < kBlockSize; ++n) {
        // Apply contact events due at this sample.
        for (int32_t i = 0; i < contactCount_;) {
            if (contacts_[static_cast<size_t>(i)].time <= now_) {
                applyContact(contacts_[static_cast<size_t>(i)]);
                contacts_[static_cast<size_t>(i)] = contacts_[static_cast<size_t>(--contactCount_)];
            } else {
                ++i;
            }
        }
        if (gainsDirty_) rebuildGains();

        for (int32_t w = 0; w < ToneGenerator::kWheels; ++w) {
            const auto i = static_cast<size_t>(w);
            gain_[i] += (target_[i] - gain_[i]) * smooth;
            mixed_[i] = gain_[i] + percEnv_ * percGain_[i] + leak;
        }
        float x = generator_.tick(mixed_.data());
        percEnv_ *= percDecay;

        // Contact click: a short burst of band-limited noise.
        x += clickEnv_ * clickFilter_.process(rng_.bipolar());
        clickEnv_ *= clickDecay;

        mono_[static_cast<size_t>(n)] = x * kOutputGain;
        ++now_;
    }

    vibrato_.process(mono_.data(), kBlockSize);

    // Tube preamp: asymmetric soft clipping, level-compensated, then the treble control.
    for (int32_t n = 0; n < kBlockSize; ++n) {
        const float g = drive_.next();
        float x = mono_[static_cast<size_t>(n)];
        x = (std::tanh(g * x + 0.1f) - std::tanh(0.1f)) / (0.75f + 0.25f * g);
        x = toneFilter_.process(x) * expression_.next() * kPostGain;
        mono_[static_cast<size_t>(n)] = x;
    }

    rotary_.process(mono_.data(), left, right, kBlockSize);
    silentBlocks_ = (heldCount_ == 0 && contactCount_ == 0) ? silentBlocks_ + 1 : 0;
}

float TonewheelOrgan::keyLevel(int32_t key) const noexcept {
    if (key < 0 || key >= kNumKeys) return 0.0f;
    return held88_[static_cast<size_t>(key)] ? 0.85f : 0.0f;
}

}  // namespace hk

/**
 * @file ElectricPiano.cpp
 * @brief Electric piano instrument: voices, dampers, pedal and amplifier.
 */
#include "instruments/electric/ElectricPiano.h"

#include <algorithm>
#include <cmath>

#include "model/Temperament.h"

namespace hk {
namespace {
constexpr float kOutputGain = 0.15f;          ///< Gain staging: matches the acoustic library level.
constexpr float kDamperEngageStep = 0.25f;    ///< Per block (~5 ms to fully land).
constexpr float kKeyLevelFloorDb = -90.0f;
constexpr float kKeyLevelRangeDb = 90.0f;
}  // namespace

ElectricPiano::ElectricPiano(const ParameterStore& params, double sampleRate) : params_(params) {
    for (EpVoice& v : voices_) v.prepare(sampleRate);
    bendCoefficient_ = std::exp(-static_cast<float>(kBlockSize / sampleRate) / BendGlide::kSeconds);
    amp_.prepare(sampleRate);
    effects_.prepare(sampleRate);
    rotary_.prepare(sampleRate);
    mono_.resize(kBlockSize);
    rotL_.resize(kBlockSize);
    rotR_.resize(kBlockSize);
    damper_.fill(1.0f);
}

void ElectricPiano::noteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    EpStrike s;
    s.type = static_cast<int32_t>(params_.get(ParamId::EpType) + 0.5f);
    s.a4Hz = params_.get(ParamId::TuningA4);
    s.tuneCents = temperamentCents(static_cast<int32_t>(params_.get(ParamId::Temperament)),
                                   static_cast<int32_t>(params_.get(ParamId::TemperamentKey)), key + 21);
    s.velocity = velocity;
    s.velocityCurve = params_.get(ParamId::VelocityCurve);
    s.hardness = params_.get(ParamId::EpHardness);
    s.bell = params_.get(ParamId::EpBell);
    s.decay = params_.get(ParamId::EpDecay);
    s.tonebar = params_.get(ParamId::EpTonebar);
    s.bendRatio = bend_.ratio();
    voices_[static_cast<size_t>(key)].strike(key, s);
    held_[static_cast<size_t>(key)] = true;
    damper_[static_cast<size_t>(key)] = 0.0f;
    silentBlocks_ = 0;
}

void ElectricPiano::noteOff(int32_t key) noexcept {
    if (key >= 0 && key < kNumKeys) held_[static_cast<size_t>(key)] = false;
}

void ElectricPiano::setPedal(Pedal pedal, float value) noexcept {
    if (pedal == Pedal::Sustain) sustain_ = value;
}

void ElectricPiano::allNotesOff() noexcept {
    held_.fill(false);
    sustain_ = 0.0f;
    for (EpVoice& v : voices_) {
        if (v.active()) v.kill();
    }
}

void ElectricPiano::enforcePolyphony() noexcept {
    const auto limit = static_cast<int32_t>(params_.get(ParamId::Polyphony));
    int32_t count = 0;
    for (const EpVoice& v : voices_) count += (v.active() && !v.killing()) ? 1 : 0;
    if (count > limit) shedVoices(count - limit);
}

int32_t ElectricPiano::shedVoices(int32_t count) noexcept {
    int32_t shed = 0;
    while (shed < count) {
        EpVoice* victim = nullptr;
        float best = 0.0f;
        for (size_t k = 0; k < voices_.size(); ++k) {
            EpVoice& v = voices_[k];
            if (!v.active() || v.killing()) continue;
            const float score = v.energy() * (held_[k] ? 1e6f : 1.0f);
            if (victim == nullptr || score < best) {
                victim = &v;
                best = score;
            }
        }
        if (victim == nullptr) break;
        victim->kill();
        ++shed;
    }
    return shed;
}

void ElectricPiano::render(float* left, float* right) noexcept {
    enforcePolyphony();

    EpPickup pickup;
    pickup.type = static_cast<int32_t>(params_.get(ParamId::EpType) + 0.5f);
    pickup.symmetry = params_.get(ParamId::EpPickupSymmetry);
    pickup.proximity = params_.get(ParamId::EpPickupProximity);
    const float damperStrength = params_.get(ParamId::EpDamper);
    const bool pedalDown = sustain_ > 0.5f;

    mono_.clear();
    activeVoices_ = 0;
    const float bendRatio = bend_.step(bendCoefficient_);
    for (size_t k = 0; k < voices_.size(); ++k) {
        if (bendRatio != 1.0f && voices_[k].active()) voices_[k].bend(bendRatio);
        const float target = (held_[k] || pedalDown) ? 0.0f : 1.0f;
        damper_[k] = target < damper_[k] ? target : std::min(target, damper_[k] + kDamperEngageStep);
        EpVoice& v = voices_[k];
        if (!v.active()) continue;
        v.render(mono_.data(), kBlockSize, pickup, damper_[k], damperStrength);
        ++activeVoices_;
    }
    for (int32_t n = 0; n < kBlockSize; ++n) mono_[static_cast<size_t>(n)] *= kOutputGain;

    EpAmpSettings a;
    a.drive = params_.get(ParamId::EpDrive);
    a.bassDb = params_.get(ParamId::EpBass);
    a.trebleDb = params_.get(ParamId::EpTreble);
    a.tremoloDepth = params_.get(ParamId::EpTremoloDepth);
    a.tremoloRateHz = params_.get(ParamId::EpTremoloRate);
    a.stereoTremolo = params_.get(ParamId::EpTremoloStereo) >= 0.5f;
    a.width = params_.get(ParamId::StereoWidth);
    amp_.setSettings(a);
    amp_.processPreamp(mono_.data(), kBlockSize);

    EffectSettings fx;
    fx.phaser = params_.get(ParamId::FxPhaser);
    fx.phaserRateHz = params_.get(ParamId::FxPhaserRate);
    fx.chorus = params_.get(ParamId::FxChorus);
    fx.chorusRateHz = params_.get(ParamId::FxChorusRate);
    fx.delay = params_.get(ParamId::FxDelay);
    fx.delayMs = echoMilliseconds(params_.get(ParamId::FxDelaySync), params_.get(ParamId::FxDelayTime), tempo_);
    fx.delayFeedback = params_.get(ParamId::FxDelayFeedback);
    effects_.setSettings(fx);
    effects_.processPhaser(mono_.data(), kBlockSize);

    amp_.processTremolo(mono_.data(), left, right, kBlockSize);
    const float rotaryAmount = params_.get(ParamId::FxRotary);
    if (rotaryAmount > 0.0f) {
        RotarySettings r;
        r.speed = static_cast<int32_t>(params_.get(ParamId::RotarySpeed) + 0.5f);
        r.mix = 1.0f;
        r.width = params_.get(ParamId::StereoWidth);
        rotary_.setSettings(r);
        rotary_.process(mono_.data(), rotL_.data(), rotR_.data(), kBlockSize);
        // The rotating horn beams sound away from the mics half the time: make up ~4 dB so
        // switching the rotary in does not drop the level.
        constexpr float kRotaryMakeup = 1.6f;
        for (int32_t n = 0; n < kBlockSize; ++n) {
            left[n] += rotaryAmount * (kRotaryMakeup * rotL_[static_cast<size_t>(n)] - left[n]);
            right[n] += rotaryAmount * (kRotaryMakeup * rotR_[static_cast<size_t>(n)] - right[n]);
        }
    }
    effects_.processStereo(left, right, kBlockSize);

    silentBlocks_ = activeVoices_ == 0 ? silentBlocks_ + 1 : 0;
}

float ElectricPiano::keyLevel(int32_t key) const noexcept {
    if (key < 0 || key >= kNumKeys) return 0.0f;
    const EpVoice& v = voices_[static_cast<size_t>(key)];
    if (!v.active()) return 0.0f;
    const float db = 10.0f * std::log10(v.energy() + 1e-30f);
    return std::clamp((db - kKeyLevelFloorDb) / kKeyLevelRangeDb, 0.0f, 1.0f);
}

}  // namespace hk

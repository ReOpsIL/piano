/**
 * @file Synthesizer.cpp
 * @brief Voice allocation, modulation and parameter reading.
 */
#include "instruments/synth/Synthesizer.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"
#include "model/Temperament.h"

namespace hk {
namespace {
constexpr float kOutputGain = 0.16f;  ///< Sets the library level (preset_levels.py).
constexpr float kMaxLfoFilterOctaves = 2.0f;
constexpr float kMaxVibratoCents = 50.0f;
constexpr float kSustainThreshold = 0.5f;
}  // namespace

Synthesizer::Synthesizer(const ParameterStore& params, double sampleRate) : params_(params), fs_(sampleRate) {
    for (SynthVoice& voice : voices_) voice.prepare(sampleRate);
}

SynthSettings Synthesizer::readSettings() noexcept {
    const auto get = [&](ParamId id) { return params_.get(id); };
    SynthSettings s;
    s.wave1 = static_cast<int32_t>(get(ParamId::SynthWave1));
    s.wave2 = static_cast<int32_t>(get(ParamId::SynthWave2));
    s.osc2Mix = get(ParamId::SynthOsc2Mix);
    s.osc2Semitones = get(ParamId::SynthOsc2Semitones);
    s.detuneCents = get(ParamId::SynthDetune);
    s.sub = get(ParamId::SynthSub);
    s.noise = get(ParamId::SynthNoise);
    s.unison = static_cast<int32_t>(get(ParamId::SynthUnison));
    s.spreadCents = get(ParamId::SynthSpread);
    s.cutoffHz = get(ParamId::SynthCutoff);
    s.resonance = get(ParamId::SynthResonance);
    s.filterEnv = get(ParamId::SynthFilterEnv);
    s.keyTrack = get(ParamId::SynthKeyTrack);
    s.velocityToFilter = get(ParamId::SynthVelocity);
    s.filterAttack = get(ParamId::SynthFilterAttack);
    s.filterDecay = get(ParamId::SynthFilterDecay);
    s.filterSustain = get(ParamId::SynthFilterSustain);
    s.filterRelease = get(ParamId::SynthFilterRelease);
    s.attack = get(ParamId::SynthAttack);
    s.decay = get(ParamId::SynthDecay);
    s.sustain = get(ParamId::SynthSustain);
    s.release = get(ParamId::SynthRelease);

    const double inc = kTwoPi * get(ParamId::SynthLfoRate) * kBlockSize / fs_;
    lfoPhase_ += inc;
    if (lfoPhase_ > kTwoPi) lfoPhase_ -= kTwoPi;
    const auto lfo = static_cast<float>(std::sin(lfoPhase_));
    s.pitchRatio = std::pow(2.0f, lfo * get(ParamId::SynthVibrato) * kMaxVibratoCents / 1200.0f);
    s.cutoffRatio = std::pow(2.0f, lfo * get(ParamId::SynthLfoFilter) * kMaxLfoFilterOctaves);
    tremolo_ = 1.0f - 0.5f * get(ParamId::SynthTremolo) * (1.0f + lfo);
    return s;
}

void Synthesizer::noteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    const int32_t midi = key + 21;
    const double cents = temperamentCents(static_cast<int32_t>(params_.get(ParamId::Temperament)),
                                          static_cast<int32_t>(params_.get(ParamId::TemperamentKey)), midi);
    const double hz = midiToHz(static_cast<double>(midi), params_.get(ParamId::TuningA4)) * centsToRatio(cents);
    const float curve = params_.get(ParamId::VelocityCurve);
    voices_[k].noteOn(key, hz, std::pow(std::clamp(velocity, 0.0f, 1.0f), curve), SynthSettings{});
    held_[k] = true;
    sustained_[k] = false;
    enforcePolyphony();
}

void Synthesizer::noteOff(int32_t key) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    held_[k] = false;
    if (sustain_ >= kSustainThreshold) {
        sustained_[k] = true;
    } else {
        voices_[k].noteOff();
    }
}

void Synthesizer::setPedal(Pedal pedal, float value) noexcept {
    if (pedal != Pedal::Sustain) return;
    sustain_ = value;
    if (value >= kSustainThreshold) return;
    for (size_t k = 0; k < voices_.size(); ++k) {
        if (sustained_[k]) {
            sustained_[k] = false;
            voices_[k].noteOff();
        }
    }
}

void Synthesizer::allNotesOff() noexcept {
    held_.fill(false);
    sustained_.fill(false);
    sustain_ = 0.0f;
    for (SynthVoice& voice : voices_) voice.noteOff();
}

void Synthesizer::enforcePolyphony() noexcept {
    const auto limit = static_cast<int32_t>(params_.get(ParamId::Polyphony));
    int32_t count = 0;
    // Notes already fading out are on their way: they must not be stolen twice, or the quietest
    // one would be chosen again and again and nothing else would ever make room.
    for (const SynthVoice& voice : voices_) count += voice.active() && !voice.killed();
    while (count > limit) {
        // Steal the quietest note, preferring one that has been released.
        SynthVoice* quietest = nullptr;
        float lowest = 1e9f;
        for (size_t k = 0; k < voices_.size(); ++k) {
            SynthVoice& voice = voices_[k];
            if (!voice.active() || voice.killed()) continue;
            const float score = voice.level() + (held_[k] ? 1.0f : 0.0f);
            if (score < lowest) {
                lowest = score;
                quietest = &voice;
            }
        }
        if (quietest == nullptr) return;
        quietest->kill();
        --count;
    }
}

void Synthesizer::render(float* left, float* right) noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    std::fill_n(left, B, 0.0f);
    std::fill_n(right, B, 0.0f);
    const SynthSettings settings = readSettings();
    int32_t active = 0;
    for (SynthVoice& voice : voices_) {
        if (voice.active()) {
            voice.render(left, right, kBlockSize, settings);
            active += voice.active();
        }
    }
    activeVoices_ = active;
    const float gain = kOutputGain * tremolo_;
    for (size_t n = 0; n < B; ++n) {
        left[n] *= gain;
        right[n] *= gain;
    }
}

float Synthesizer::keyLevel(int32_t key) const noexcept {
    if (key < 0 || key >= kNumKeys) return 0.0f;
    return std::min(1.0f, std::sqrt(voices_[static_cast<size_t>(key)].level()));
}

}  // namespace hk

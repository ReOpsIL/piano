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
constexpr float kLfoSlew = 0.35f;  ///< Per block: takes the click off the stepped LFO shapes.

enum class VoiceMode : int32_t { Poly, Mono, Legato };
enum class LfoShape : int32_t { Sine, Triangle, Saw, Square, SampleHold };

/** Positions a note can take under Pan Spread. Scattered, so neighbouring notes land apart. */
constexpr std::array<float, 8> kPanSlots = {-1.0f, 0.43f, -0.71f, 0.71f, -0.14f, 1.0f, -0.43f, 0.14f};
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
    s.pulseWidth = get(ParamId::SynthPulseWidth);
    s.sync = get(ParamId::SynthSync) >= 0.5f;
    s.filterType = static_cast<int32_t>(get(ParamId::SynthFilterType));
    s.drive = get(ParamId::SynthDrive);
    s.polyEnv = get(ParamId::SynthPolyEnv);
    s.polyOsc = get(ParamId::SynthPolyOsc);
    s.polyDest = static_cast<int32_t>(get(ParamId::SynthPolyDest));
    s.vintage = get(ParamId::SynthVintage);
    s.glide = get(ParamId::SynthGlide);
    s.lfoDelay = get(ParamId::SynthLfoDelay);

    s.lfo = nextLfoValue(static_cast<int32_t>(get(ParamId::SynthLfoShape)));
    s.vibratoOctaves = get(ParamId::SynthVibrato) * kMaxVibratoCents / 1200.0f;
    s.filterLfoOctaves = get(ParamId::SynthLfoFilter) * kMaxLfoFilterOctaves;
    s.pulseLfo = get(ParamId::SynthLfoPulse);
    tremolo_ = 1.0f - 0.5f * get(ParamId::SynthTremolo) * (1.0f + s.lfo);
    return s;
}

float Synthesizer::nextLfoValue(int32_t shape) noexcept {
    static constexpr std::array<float, 6> kCyclesPerBeat = {0.0f, 0.25f, 0.5f, 1.0f, 2.0f, 4.0f};
    const auto sync = static_cast<size_t>(params_.get(ParamId::SynthLfoSync));
    const float hz = sync == 0 ? params_.get(ParamId::SynthLfoRate) : kCyclesPerBeat[sync % kCyclesPerBeat.size()] * tempo_ / 60.0f;
    const double inc = kTwoPi * hz * kBlockSize / fs_;
    lfoPhase_ += inc;
    const bool wrapped = lfoPhase_ > kTwoPi;
    if (wrapped) lfoPhase_ -= kTwoPi;
    const auto t = static_cast<float>(lfoPhase_ / kTwoPi);
    switch (static_cast<LfoShape>(shape)) {
        case LfoShape::Sine:
            return static_cast<float>(std::sin(lfoPhase_));
        case LfoShape::Triangle:
            return 4.0f * std::abs(t - 0.5f) - 1.0f;
        case LfoShape::Saw:
            return 2.0f * t - 1.0f;
        case LfoShape::Square:
            lfoSmooth_ += kLfoSlew * ((t < 0.5f ? 1.0f : -1.0f) - lfoSmooth_);
            return lfoSmooth_;
        case LfoShape::SampleHold:
            if (wrapped) {
                lfoNoise_ ^= lfoNoise_ << 13;
                lfoNoise_ ^= lfoNoise_ >> 17;
                lfoNoise_ ^= lfoNoise_ << 5;
                lfoHeld_ = static_cast<float>(lfoNoise_) * 4.656613e-10f - 1.0f;
            }
            lfoSmooth_ += kLfoSlew * (lfoHeld_ - lfoSmooth_);
            return lfoSmooth_;
    }
    return 0.0f;
}

double Synthesizer::keyFrequency(int32_t key) const noexcept {
    const int32_t midi = key + 21;
    const double cents = temperamentCents(static_cast<int32_t>(params_.get(ParamId::Temperament)),
                                          static_cast<int32_t>(params_.get(ParamId::TemperamentKey)), midi);
    return midiToHz(static_cast<double>(midi), params_.get(ParamId::TuningA4)) * centsToRatio(cents);
}

void Synthesizer::moveMonoVoice(int32_t key, float velocity, bool retrigger) noexcept {
    const auto from = static_cast<size_t>(monoKey_);
    const auto to = static_cast<size_t>(key);
    const double hz = keyFrequency(key);
    if (from != to) {
        voices_[to] = voices_[from];
        voices_[from] = SynthVoice{};
        voices_[from].prepare(fs_);
        sustained_[from] = false;
    }
    voices_[to].slideTo(key, hz, velocity, params_.get(ParamId::SynthGlide) > 0.0f, retrigger);
    monoKey_ = key;
    lastHz_ = hz;
}

int32_t Synthesizer::latestHeldKey() const noexcept {
    int32_t latest = -1;
    uint32_t newest = 0;
    for (int32_t k = 0; k < kNumKeys; ++k) {
        const auto i = static_cast<size_t>(k);
        if (held_[i] && pressOrder_[i] >= newest) {
            newest = pressOrder_[i];
            latest = k;
        }
    }
    return latest;
}

void Synthesizer::noteOn(int32_t key, float velocity) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    const double hz = keyFrequency(key);
    const float curve = params_.get(ParamId::VelocityCurve);
    const float shaped = std::pow(std::clamp(velocity, 0.0f, 1.0f), curve);
    const auto mode = static_cast<VoiceMode>(static_cast<int32_t>(params_.get(ParamId::SynthVoiceMode)));

    const bool wasHolding = latestHeldKey() >= 0;
    held_[k] = true;
    sustained_[k] = false;
    pressOrder_[k] = ++pressCount_;
    pressVelocity_[k] = shaped;

    if (mode != VoiceMode::Poly && monoKey_ >= 0 && voices_[static_cast<size_t>(monoKey_)].active()) {
        moveMonoVoice(key, shaped, mode == VoiceMode::Mono || !wasHolding);
        return;
    }

    SynthNoteStart start;
    if (params_.get(ParamId::SynthGlide) > 0.0f && lastHz_ > 0.0) {
        start.glideSemitones = static_cast<float>(12.0 * std::log2(lastHz_ / hz));
    }
    start.pan = params_.get(ParamId::SynthPanSpread) * kPanSlots[panSlot_];
    panSlot_ = (panSlot_ + 1) % kPanSlots.size();
    start.delayLfo = params_.get(ParamId::SynthLfoDelay) > 0.0f;
    voices_[k].noteOn(key, hz, shaped, start);
    lastHz_ = hz;
    if (mode != VoiceMode::Poly) monoKey_ = key;
    enforcePolyphony();
}

void Synthesizer::noteOff(int32_t key) noexcept {
    if (key < 0 || key >= kNumKeys) return;
    const auto k = static_cast<size_t>(key);
    held_[k] = false;
    if (key == monoKey_ && params_.get(ParamId::SynthVoiceMode) >= 1.0f) {
        const int32_t back = latestHeldKey();
        if (back >= 0) {
            moveMonoVoice(back, pressVelocity_[static_cast<size_t>(back)], false);
            return;
        }
    }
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
    monoKey_ = -1;
    for (SynthVoice& voice : voices_) voice.noteOff();
}

void Synthesizer::enforcePolyphony() noexcept {
    const auto limit = static_cast<int32_t>(params_.get(ParamId::Polyphony));
    int32_t count = 0;
    // Notes already fading out are on their way: they must not be stolen twice, or the quietest
    // one would be chosen again and again and nothing else would ever make room.
    for (const SynthVoice& voice : voices_) count += voice.active() && !voice.killed();
    if (count > limit) shedVoices(count - limit);
}

int32_t Synthesizer::shedVoices(int32_t count) noexcept {
    int32_t shed = 0;
    while (shed < count) {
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
        if (quietest == nullptr) break;
        quietest->kill();
        ++shed;
    }
    return shed;
}

void Synthesizer::render(float* left, float* right) noexcept {
    const auto B = static_cast<size_t>(kBlockSize);
    std::fill_n(left, B, 0.0f);
    std::fill_n(right, B, 0.0f);
    SynthSettings settings = readSettings();
    bend_.step(std::exp(-static_cast<float>(kBlockSize / fs_) / BendGlide::kSeconds));
    settings.bendRatio = bend_.ratio();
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

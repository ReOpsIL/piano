/**
 * @file SynthVoice.cpp
 * @brief Band-limited oscillators, the zero-delay filter and the envelopes.
 */
#include "instruments/synth/SynthVoice.h"

#include <algorithm>
#include <cmath>

namespace hk {
namespace {

constexpr float kSqrt2f = 1.41421356f;
constexpr float kKillSeconds = 0.008f;
constexpr float kSilence = 1e-4f;
constexpr float kAttackCurveFloor = 0.0005f;
constexpr float kFilterEnvOctaves = 6.0f;
constexpr float kVelocityFilterOctaves = 3.0f;
constexpr float kPolyEnvSemitones = 48.0f;   ///< Full Poly Mod from the envelope, to oscillator 1's pitch.
constexpr float kPolyEnvWidth = 0.45f;       ///< ...to its pulse width.
constexpr float kPolyOscOctaves = 4.0f;      ///< Full Poly Mod from oscillator 2, to pitch.
constexpr float kPolyFilterOctaves = 3.0f;   ///< ...to the filter.
constexpr float kMaxDrive = 7.0f;            ///< Added gain into the saturation at full Drive.
constexpr float kMaxFilterG = 6.3f;          ///< tan(0.45 pi): keeps audio-rate sweeps below Nyquist.
constexpr float kSecondStageDamping = 1.4f;  ///< Second stage of the 4-pole filter: no resonance of its own.
constexpr float kPulseLfoDepth = 0.45f;
constexpr float kMinPulseWidth = 0.05f;
constexpr float kVintagePitchCents = 8.0f;
constexpr float kVintageOsc2Cents = 5.0f;
constexpr float kVintageDriftCents = 3.0f;
constexpr float kVintageCutoffOctaves = 0.25f;
constexpr float kVintageEnvelope = 0.25f;
constexpr float kNoBlep = 1e-6f;             ///< Reads a wave at a phase without its band-limiting.
constexpr float kDriftHz = 0.2f;             ///< Slowest wander; each voice adds up to as much again.

/** Rate of an exponential approaching its target within `seconds`, reaching about -60 dB. */
inline float expCoefficient(float seconds, float rate) noexcept {
    return std::exp(-6.9f / (std::max(seconds, 0.0005f) * rate));
}

/** Two-sample polynomial correction around a discontinuity at phase 0. */
inline float polyBlep(float t, float dt) noexcept {
    if (t < dt) {
        const float x = t / dt;
        return x + x - x * x - 1.0f;
    }
    if (t > 1.0f - dt) {
        const float x = (t - 1.0f) / dt;
        return x * x + x + x + 1.0f;
    }
    return 0.0f;
}

/** 2^x for audio-rate modulation, within 0.1 % over -6..6 octaves. */
inline float pow2Approx(float x) noexcept {
    static constexpr std::array<float, 13> kOctaves = {1.0f / 64.0f, 1.0f / 32.0f, 1.0f / 16.0f, 0.125f, 0.25f, 0.5f, 1.0f,
                                                       2.0f, 4.0f, 8.0f, 16.0f, 32.0f, 64.0f};
    x = std::clamp(x, -6.0f, 5.999f);
    const float whole = std::floor(x);
    const float f = x - whole;
    return kOctaves[static_cast<size_t>(static_cast<int32_t>(whole) + 6)] * (1.0f + f * (0.6960f + f * (0.2248f + f * 0.0792f)));
}

/** Soft saturation that levels off at +-1, as an overdriven input stage does. */
inline float saturate(float x) noexcept { return x / std::sqrt(1.0f + x * x); }

/** Coefficients of a zero-delay state-variable filter (Zavalishin's topology-preserving form). */
struct Svf {
    float a1, a2, a3;
    Svf(float g, float k) noexcept {
        a1 = 1.0f / (1.0f + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }
    /** One sample: leaves the band-pass in `band` and the low-pass in `low`. */
    void tick(float x, float& lowState, float& bandState, float& band, float& low) const noexcept {
        const float v3 = x - lowState;
        band = a1 * bandState + a2 * v3;
        low = lowState + a2 * bandState + a3 * v3;
        bandState = 2.0f * band - bandState;
        lowState = 2.0f * low - lowState;
    }
};

/** Picks the output of the first filter stage. Band-pass is scaled to unity at its peak. */
inline float filterOutput(int32_t type, float input, float band, float low, float k) noexcept {
    switch (type) {
        case 2: return k * band;
        case 3: return input - k * band - low;
        case 4: return input - k * band;
        default: return low;
    }
}

inline float oscillator(int32_t wave, float t, float dt, float width = 0.5f) noexcept {
    switch (wave) {
        case 0:  // saw
            return 2.0f * t - 1.0f - polyBlep(t, dt);
        case 1: {  // pulse: the offset keeps it centred, as AC coupling does on the real circuits
            const float shifted = t + 1.0f - width >= 1.0f ? t - width : t + 1.0f - width;
            return (t < width ? 1.0f : -1.0f) + polyBlep(t, dt) - polyBlep(shifted, dt) + 1.0f - 2.0f * width;
        }
        case 2:  // triangle: its slope changes but the wave does not jump, so it barely aliases
            return 4.0f * std::abs(t - 0.5f) - 1.0f;
        default:
            return fastSine(t);
    }
}

inline float wrap(float t) noexcept { return t >= 1.0f ? t - 1.0f : t; }

/** The jump a waveform makes by itself at phase 0, which oscillator() already band-limits. */
inline float ownJump(int32_t wave) noexcept {
    if (wave == 0) return -2.0f;
    return wave == 1 ? 2.0f : 0.0f;
}

}  // namespace

void SynthVoice::noteOn(int32_t key, double frequencyHz, float velocity, const SynthNoteStart& start) noexcept {
    const bool fresh = stage_ == Stage::Off;
    key_ = key;
    frequency_ = frequencyHz;
    velocity_ = velocity;
    velocityGain_ = 0.35f + 0.65f * velocity;
    if (fresh) {
        // Free-running phases: every note of a pad starts differently, as on an analogue synth.
        noiseState_ = 0x9E3779B9u * static_cast<uint32_t>(key + 1) | 1u;
        for (int32_t u = 0; u < kMaxUnison; ++u) {
            const auto seed = static_cast<float>((key * 37 + u * 61) % 97) / 97.0f;
            phase1_[static_cast<size_t>(u)] = seed;
            phase2_[static_cast<size_t>(u)] = wrap(seed + 0.37f);
        }
        syncResidual_.fill(0.0f);
        subPhase_ = 0.0f;
        lowL_ = bandL_ = lowR_ = bandR_ = 0.0f;
        low2L_ = band2L_ = low2R_ = band2R_ = 0.0f;
        filterEnv_ = 0.0f;
        pitchRamp_ = 0.0f;  // the first block starts where the envelope is
        lfoFade_ = start.delayLfo ? 0.0f : 1.0f;

        // Vintage: each key is its own slightly different voice, and stays that way. The hash is
        // local so it does not disturb the noise sequence.
        uint32_t hash = 0x2545F491u * static_cast<uint32_t>(key + 1);
        const auto stray = [&hash] {
            hash ^= hash << 13;
            hash ^= hash >> 17;
            hash ^= hash << 5;
            return static_cast<float>(hash) * 4.656613e-10f - 1.0f;
        };
        strayPitch_ = stray();
        strayOsc2_ = stray();
        strayCutoff_ = stray();
        strayEnvelope_ = stray();
        driftPhase_ = 0.5f * (stray() + 1.0f);
        driftRate_ = kDriftHz * (1.5f + 0.5f * stray());
    }
    glideSemitones_ = start.glideSemitones;
    if (start.pan == 0.0f) {
        panL_ = panR_ = 1.0f;
    } else {
        const float angle = (start.pan + 1.0f) * 0.25f * static_cast<float>(kPi);
        panL_ = kSqrt2f * std::cos(angle);
        panR_ = kSqrt2f * std::sin(angle);
    }
    stage_ = Stage::Attack;
    filterRising_ = true;
}

void SynthVoice::slideTo(int32_t key, double frequencyHz, float velocity, bool glide, bool retrigger) noexcept {
    const auto interval = static_cast<float>(12.0 * std::log2(frequency_ / frequencyHz));
    glideSemitones_ = glide ? glideSemitones_ + interval : 0.0f;
    key_ = key;
    frequency_ = frequencyHz;
    velocity_ = velocity;
    velocityGain_ = 0.35f + 0.65f * velocity;
    if (retrigger) {
        stage_ = Stage::Attack;
        filterRising_ = true;
    }
}

void SynthVoice::noteOff() noexcept {
    if (stage_ != Stage::Off && stage_ != Stage::Kill) stage_ = Stage::Release;
}

void SynthVoice::kill() noexcept {
    if (stage_ != Stage::Off) stage_ = Stage::Kill;
}

void SynthVoice::render(float* left, float* right, int32_t frames, const SynthSettings& s) noexcept {
    if (stage_ == Stage::Off) return;
    const auto rate = static_cast<float>(fs_);
    const auto nyquistHz = 0.45f * rate;

    // ---- Per-voice variation and the delayed LFO ----------------------------------------------
    const float blockRate = rate / static_cast<float>(frames);
    const float envelopeScale = 1.0f + s.vintage * strayEnvelope_ * kVintageEnvelope;
    if (lfoFade_ < 1.0f) lfoFade_ = std::min(1.0f, lfoFade_ + 1.0f / (std::max(s.lfoDelay, 0.001f) * blockRate));
    const float lfo = s.lfo * lfoFade_;
    float pitch = std::pow(2.0f, lfo * s.vibratoOctaves) * s.bendRatio;
    if (s.vintage > 0.0f) {
        driftPhase_ += driftRate_ / blockRate;
        if (driftPhase_ >= 1.0f) driftPhase_ -= 1.0f;
        const float cents = strayPitch_ * kVintagePitchCents + fastSine(driftPhase_) * kVintageDriftCents;
        pitch *= std::pow(2.0f, s.vintage * cents / 1200.0f);
    }
    if (glideSemitones_ != 0.0f) {
        pitch *= std::pow(2.0f, glideSemitones_ / 12.0f);
        glideSemitones_ *= expCoefficient(s.glide, blockRate);
        if (std::abs(glideSemitones_) < 0.002f) glideSemitones_ = 0.0f;
    }

    // ---- Filter envelope, per block ----------------------------------------------------------
    const bool inRelease = releasing();
    if (inRelease) {
        const float c = expCoefficient(s.filterRelease * envelopeScale, blockRate);
        filterEnv_ *= c;
    } else if (filterRising_) {
        filterEnv_ += 1.0f / (std::max(s.filterAttack * envelopeScale, 0.001f) * blockRate);
        if (filterEnv_ >= 1.0f) {
            filterEnv_ = 1.0f;
            filterRising_ = false;
        }
    } else {
        const float c = expCoefficient(s.filterDecay * envelopeScale, blockRate);
        filterEnv_ = s.filterSustain + (filterEnv_ - s.filterSustain) * c;
    }

    // ---- Filter coefficients ------------------------------------------------------------------
    const bool polyToFilter = s.polyDest == 2;
    const float keyOctaves = s.keyTrack * static_cast<float>(key_ - 39) / 12.0f;
    float octaves = keyOctaves + s.filterEnv * kFilterEnvOctaves * filterEnv_ +
                    s.velocityToFilter * kVelocityFilterOctaves * (velocity_ - 0.5f);
    octaves += lfo * s.filterLfoOctaves + s.vintage * strayCutoff_ * kVintageCutoffOctaves;
    if (polyToFilter) octaves += s.polyEnv * kFilterEnvOctaves * filterEnv_;
    const float cutoff = std::clamp(s.cutoffHz * std::pow(2.0f, octaves), 20.0f, nyquistHz);
    const float g = std::tan(static_cast<float>(kPi) * cutoff / rate);
    const float k = 2.0f - 1.95f * std::clamp(s.resonance, 0.0f, 1.0f);
    const Svf steady(g, k);
    const Svf second(g, kSecondStageDamping);
    const bool fourPole = s.filterType == 1;
    const float filterFm = polyToFilter ? s.polyOsc * kPolyFilterOctaves : 0.0f;
    const float driveGain = 1.0f + s.drive * kMaxDrive;

    // ---- Oscillator increments ----------------------------------------------------------------
    const int32_t unison = std::clamp(s.unison, 1, kMaxUnison);
    const auto base = static_cast<float>(frequency_ / fs_) * pitch;
    const float osc2Stray = s.vintage * strayOsc2_ * kVintageOsc2Cents;
    const float osc2Ratio = std::pow(2.0f, s.osc2Semitones / 12.0f + (s.detuneCents + osc2Stray) / 1200.0f);
    std::array<float, kMaxUnison> inc1{}, inc2{}, panL{}, panR{};
    for (int32_t u = 0; u < unison; ++u) {
        const float position = unison > 1 ? 2.0f * static_cast<float>(u) / static_cast<float>(unison - 1) - 1.0f : 0.0f;
        const float ratio = std::pow(2.0f, position * 0.5f * s.spreadCents / 1200.0f);
        const auto i = static_cast<size_t>(u);
        inc1[i] = std::min(base * ratio, 0.45f);
        inc2[i] = std::min(base * ratio * osc2Ratio, 0.45f);
        const float angle = (position + 1.0f) * 0.25f * static_cast<float>(kPi);  // equal-power pan
        panL[i] = std::cos(angle);
        panR[i] = std::sin(angle);
    }
    const float unisonGain = 1.0f / std::sqrt(static_cast<float>(unison));
    const float mix2 = std::clamp(s.osc2Mix, 0.0f, 1.0f);
    const float subInc = 0.5f * base;
    const float attackStep = 1.0f / (std::max(s.attack * envelopeScale, 0.001f) * rate);
    const float decayCoeff = expCoefficient(s.decay * envelopeScale, rate);
    const float releaseCoeff = expCoefficient(s.release * envelopeScale, rate);
    const float killCoeff = expCoefficient(kKillSeconds, rate);
    const float gain = velocityGain_ * unisonGain;

    // ---- Poly Mod ------------------------------------------------------------------------------
    const float widthBase = std::clamp(s.pulseWidth + lfo * s.pulseLfo * kPulseLfoDepth +
                                           (s.polyDest == 1 ? s.polyEnv * kPolyEnvWidth * filterEnv_ : 0.0f),
                                       kMinPulseWidth, 1.0f - kMinPulseWidth);
    const float width2 = std::clamp(s.pulseWidth + lfo * s.pulseLfo * kPulseLfoDepth, kMinPulseWidth, 1.0f - kMinPulseWidth);
    const float widthFm = s.polyDest == 1 && s.wave1 == 1 ? s.polyOsc * kPolyEnvWidth : 0.0f;
    const bool polyToPitch = s.polyDest == 0 && (s.polyEnv > 0.0f || s.polyOsc > 0.0f);
    const float pitchFm = s.polyDest == 0 ? s.polyOsc * kPolyOscOctaves : 0.0f;
    // The envelope moves per block, so its pitch is ramped across the block: a sweep of octaves in
    // steps would be heard as a buzz at the block rate.
    const float pitchTarget = polyToPitch ? std::pow(2.0f, s.polyEnv * kPolyEnvSemitones * filterEnv_ / 12.0f) : 1.0f;
    float pitchRamp = pitchRamp_ > 0.0f ? pitchRamp_ : pitchTarget;
    const float pitchStep = (pitchTarget - pitchRamp) / static_cast<float>(frames);
    pitchRamp_ = pitchTarget;
    const bool needOsc2 = mix2 > 0.0f || s.polyOsc > 0.0f;
    const float jump1 = ownJump(s.wave1);

    for (int32_t n = 0; n < frames; ++n) {
        float l = 0.0f, r = 0.0f, modulator = 0.0f;
        pitchRamp += pitchStep;
        for (int32_t u = 0; u < unison; ++u) {
            const auto i = static_cast<size_t>(u);
            const float b = needOsc2 ? oscillator(s.wave2, phase2_[i], inc2[i], width2) : 0.0f;
            modulator += b;
            float inc = inc1[i];
            if (polyToPitch) inc = std::min(inc * pitchRamp * (pitchFm > 0.0f ? pow2Approx(pitchFm * b) : 1.0f), 0.45f);
            const float width = widthFm > 0.0f ? std::clamp(widthBase + widthFm * b, kMinPulseWidth, 1.0f - kMinPulseWidth)
                                               : widthBase;
            float a = oscillator(s.wave1, phase1_[i], inc, width) + syncResidual_[i];
            syncResidual_[i] = 0.0f;
            float next1 = wrap(phase1_[i] + inc);
            const float next2 = phase2_[i] + inc2[i];
            if (s.sync && next2 >= 1.0f) {
                // Oscillator 2 wrapped `since` samples ago: oscillator 1 restarts at that moment,
                // and the jump is spread over the two samples around it (polyBLEP, as for the
                // waves themselves) or the reset would alias badly at high pitches.
                const float since = (next2 - 1.0f) / inc2[i];
                const float atReset = wrap(phase1_[i] + (1.0f - since) * inc);
                const float jump = oscillator(s.wave1, kNoBlep, kNoBlep * 0.1f, width) -
                                   oscillator(s.wave1, atReset, kNoBlep * 0.1f, width);
                a += 0.5f * jump * since * since;
                const float rest = 1.0f - since;
                syncResidual_[i] = -0.5f * (jump - jump1) * rest * rest;
                next1 = since * inc;
            }
            phase1_[i] = next1;
            phase2_[i] = wrap(next2);
            const float x = (1.0f - 0.5f * mix2) * a + 0.5f * mix2 * b;
            l += x * panL[i];
            r += x * panR[i];
        }
        if (s.sub > 0.0f) {
            const float sub = s.sub * (subPhase_ < 0.5f ? 0.7f : -0.7f);
            subPhase_ = wrap(subPhase_ + subInc);
            l += sub;
            r += sub;
        }
        if (s.noise > 0.0f) {
            noiseState_ ^= noiseState_ << 13;
            noiseState_ ^= noiseState_ >> 17;
            noiseState_ ^= noiseState_ << 5;
            const float noise = s.noise * (static_cast<float>(noiseState_) * 2.328306e-10f - 0.5f);
            l += noise;
            r += noise;
        }
        if (driveGain > 1.0f) {
            l = saturate(l * driveGain);
            r = saturate(r * driveGain);
        }

        float bandOut = 0.0f, lowOut = 0.0f;
        float outL = 0.0f, outR = 0.0f;
        if (filterFm > 0.0f) {
            // Audio-rate filter sweep: slower, so it runs only when asked for.
            const float swept = std::min(g * pow2Approx(filterFm * modulator / static_cast<float>(unison)), kMaxFilterG);
            const Svf filter(swept, k);
            filter.tick(l, lowL_, bandL_, bandOut, lowOut);
            outL = filterOutput(s.filterType, l, bandOut, lowOut, k);
            filter.tick(r, lowR_, bandR_, bandOut, lowOut);
            outR = filterOutput(s.filterType, r, bandOut, lowOut, k);
        } else {
            steady.tick(l, lowL_, bandL_, bandOut, lowOut);
            outL = filterOutput(s.filterType, l, bandOut, lowOut, k);
            steady.tick(r, lowR_, bandR_, bandOut, lowOut);
            outR = filterOutput(s.filterType, r, bandOut, lowOut, k);
        }
        if (fourPole) {
            second.tick(outL, low2L_, band2L_, bandOut, outL);
            second.tick(outR, low2R_, band2R_, bandOut, outR);
        }

        // ---- Amplifier envelope --------------------------------------------------------------
        switch (stage_) {
            case Stage::Attack:
                amp_ += attackStep;
                if (amp_ >= 1.0f) {
                    amp_ = 1.0f;
                    stage_ = Stage::Decay;
                }
                break;
            case Stage::Decay:
                amp_ = s.sustain + (amp_ - s.sustain) * decayCoeff;
                if (amp_ - s.sustain < kAttackCurveFloor) stage_ = Stage::Sustain;
                break;
            case Stage::Sustain:
                amp_ = s.sustain;
                break;
            case Stage::Release:
                amp_ *= releaseCoeff;
                break;
            case Stage::Kill:
                amp_ *= killCoeff;
                break;
            case Stage::Off:
                break;
        }
        const float output = gain * amp_ * amp_;  // squared: a closer match to how loudness falls
        left[n] += output * outL * panL_;
        right[n] += output * outR * panR_;
    }
    if (releasing() && amp_ < kSilence) {
        stage_ = Stage::Off;
        amp_ = 0.0f;
    }
    // A note whose sustain is zero has finished once its decay has.
    if (stage_ == Stage::Sustain && s.sustain <= 0.0f) {
        stage_ = Stage::Off;
        amp_ = 0.0f;
    }
}

}  // namespace hk

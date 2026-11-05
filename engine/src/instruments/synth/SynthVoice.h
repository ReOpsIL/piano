/**
 * @file SynthVoice.h
 * @brief One note of the subtractive synthesizer.
 *
 * Signal flow, per unison voice:
 *
 *   oscillator 1 ┐
 *   oscillator 2 ├─ panned across the stereo field ─► resonant low-pass ─► amp envelope
 *   sub, noise ──┘
 *
 * The oscillators are band-limited with polyBLEP: a sawtooth's jump is what makes it bright, and
 * a naive one folds that energy back as inharmonic whistling in the upper octaves. The filter is
 * a zero-delay state-variable design (trapezoidal integration), which stays stable and in tune
 * when swept hard, unlike the textbook difference equations. One filter runs per output channel,
 * because unison voices are panned before it.
 *
 * Envelopes run per sample for the amplifier and per block for the filter, which is too fast to
 * hear and saves computing tan() every sample.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/MathUtil.h"

namespace hk {

/** Settings read once per block. */
struct SynthSettings {
    int32_t wave1 = 0, wave2 = 0;  ///< 0 saw, 1 square, 2 triangle, 3 sine.
    float osc2Mix = 0.5f;
    float osc2Semitones = 0.0f;
    float detuneCents = 7.0f;   ///< Between the two oscillators.
    float sub = 0.0f, noise = 0.0f;
    int32_t unison = 1;
    float spreadCents = 12.0f;  ///< Total detune width of the unison stack.
    float cutoffHz = 3000.0f, resonance = 0.2f;
    float filterEnv = 0.4f;     ///< Envelope sweep, 0..1 of six octaves.
    float keyTrack = 0.5f;
    float velocityToFilter = 0.4f;
    float filterAttack = 0.01f, filterDecay = 0.4f, filterSustain = 0.3f, filterRelease = 0.3f;
    float attack = 0.01f, decay = 0.3f, sustain = 0.8f, release = 0.3f;
    float pitchRatio = 1.0f;    ///< Vibrato, this block.
    float cutoffRatio = 1.0f;   ///< LFO to filter, this block.
};

class SynthVoice {
public:
    static constexpr int32_t kMaxUnison = 5;

    void prepare(double sampleRate) noexcept { fs_ = sampleRate; }

    /** Starts the note, or retriggers it from its current level. */
    void noteOn(int32_t key, double frequencyHz, float velocity, const SynthSettings& s) noexcept;
    /** Enters the release stages. */
    void noteOff() noexcept;
    /** Fades the note out quickly (voice stealing, instrument changes). */
    void kill() noexcept;

    /** Adds one block to the buffers. */
    void render(float* left, float* right, int32_t frames, const SynthSettings& s) noexcept;

    bool active() const noexcept { return stage_ != Stage::Off; }
    bool releasing() const noexcept { return stage_ == Stage::Release || stage_ == Stage::Kill; }
    bool killed() const noexcept { return stage_ == Stage::Kill; }
    float level() const noexcept { return amp_; }

private:
    enum class Stage : uint8_t { Off, Attack, Decay, Sustain, Release, Kill };

    double fs_ = 48000.0;
    Stage stage_ = Stage::Off;
    float amp_ = 0.0f, filterEnv_ = 0.0f;
    float velocity_ = 0.0f, velocityGain_ = 0.0f;
    double frequency_ = 440.0;
    int32_t key_ = 0;
    std::array<float, kMaxUnison> phase1_{}, phase2_{};
    float subPhase_ = 0.0f;
    uint32_t noiseState_ = 1;
    float lowL_ = 0.0f, bandL_ = 0.0f, lowR_ = 0.0f, bandR_ = 0.0f;  ///< Filter integrators.
};

}  // namespace hk

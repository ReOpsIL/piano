/**
 * @file SynthVoice.h
 * @brief One note of the subtractive synthesizer.
 *
 * Signal flow, per unison voice:
 *
 *   oscillator 1 ┐
 *   oscillator 2 ├─ panned across the stereo field ─► drive ─► multimode filter ─► amp envelope
 *   sub, noise ──┘
 *
 * Oscillator 2 is the modulation source: oscillator 1 can hard-sync to it, and Poly Mod sends it
 * and the filter envelope to oscillator 1's pitch or width, or to the filter. That is the routing
 * of the classic polysynths, fixed on purpose so a sound needs no patching.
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
    int32_t wave1 = 0, wave2 = 0;  ///< 0 saw, 1 pulse, 2 triangle, 3 sine.
    float pulseWidth = 0.5f;
    bool sync = false;             ///< Oscillator 1 restarts with oscillator 2.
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
    int32_t filterType = 0;     ///< 0 2-pole low, 1 4-pole low, 2 band, 3 high, 4 notch.
    float drive = 0.0f;
    float polyEnv = 0.0f, polyOsc = 0.0f;  ///< Poly Mod amounts, from the filter envelope and osc 2.
    int32_t polyDest = 0;       ///< 0 osc 1 pitch, 1 osc 1 width, 2 filter.
    float vintage = 0.0f;       ///< How far each key's voice strays from the others.
    float glide = 0.0f;         ///< Portamento time.
    float lfo = 0.0f;           ///< The shared LFO's value this block, -1..1.
    float lfoDelay = 0.0f;      ///< Time for the LFO to fade in on a new note.
    float vibratoOctaves = 0.0f, filterLfoOctaves = 0.0f, pulseLfo = 0.0f;
    float bendRatio = 1.0f;     ///< The pitch wheel, as a frequency ratio.
};

/** How a note begins, beyond its pitch and velocity. */
struct SynthNoteStart {
    float glideSemitones = 0.0f;  ///< Where it glides from, relative to its own pitch.
    float pan = 0.0f;             ///< Fixed position of this note, -1..1.
    bool delayLfo = false;        ///< The LFO fades in rather than starting at full depth.
};

class SynthVoice {
public:
    static constexpr int32_t kMaxUnison = 5;

    void prepare(double sampleRate) noexcept { fs_ = sampleRate; }

    /** Starts the note, or retriggers it from its current level. */
    void noteOn(int32_t key, double frequencyHz, float velocity, const SynthNoteStart& start) noexcept;
    /**
     * Mono playing: this sounding note moves to a new key, gliding there if `glide` is set.
     * `retrigger` restarts the envelopes; without it the phrase is legato.
     */
    void slideTo(int32_t key, double frequencyHz, float velocity, bool glide, bool retrigger) noexcept;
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
    /// The filter envelope is still in its attack. It has its own stages, as on any analogue
    /// polysynth: following the amplifier's would cut a slow filter sweep short when a quick amp
    /// attack ends, and hold a quick one at its peak until a slow amp attack ends.
    bool filterRising_ = false;
    float velocity_ = 0.0f, velocityGain_ = 0.0f;
    double frequency_ = 440.0;
    int32_t key_ = 0;
    std::array<float, kMaxUnison> phase1_{}, phase2_{};
    std::array<float, kMaxUnison> syncResidual_{};  ///< Band-limiting left over from the last reset.
    float subPhase_ = 0.0f;
    uint32_t noiseState_ = 1;
    float lowL_ = 0.0f, bandL_ = 0.0f, lowR_ = 0.0f, bandR_ = 0.0f;  ///< Filter integrators.
    float low2L_ = 0.0f, band2L_ = 0.0f, low2R_ = 0.0f, band2R_ = 0.0f;  ///< Second stage, 4-pole only.
    float glideSemitones_ = 0.0f;      ///< Distance still to glide.
    float lfoFade_ = 1.0f;             ///< Delayed LFO, 0..1.
    float panL_ = 1.0f, panR_ = 1.0f;  ///< Note position; 1 and 1 in the centre.
    float pitchRamp_ = 1.0f;           ///< Poly Mod pitch at the end of the last block.
    float strayPitch_ = 0.0f, strayOsc2_ = 0.0f, strayCutoff_ = 0.0f, strayEnvelope_ = 0.0f;  ///< Vintage, -1..1.
    float driftPhase_ = 0.0f, driftRate_ = 0.0f;  ///< Slow wander of the tuning under Vintage.
};

}  // namespace hk

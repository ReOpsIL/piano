/**
 * @file Synthesizer.h
 * @brief Subtractive synthesizer: pads, strings, brass, choirs, basses and leads.
 *
 * One SynthVoice per key, a shared LFO, and the sustain pedal holding released notes. In Mono and
 * Legato the one sounding voice moves from key to key, and returns to the last key still held when
 * a note ends. Unlike the modelled instruments there is nothing physical to calibrate, so its
 * levels come from the preset library (tools/analysis/preset_levels.py).
 */
#pragma once

#include <array>

#include "core/Parameters.h"
#include "dsp/PitchBend.h"
#include "instruments/Instrument.h"
#include "instruments/synth/SynthVoice.h"

namespace hk {

class Synthesizer final : public Instrument {
public:
    Synthesizer(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setTempo(float bpm) noexcept override { tempo_ = bpm; }
    void setPitchBend(float semitones) noexcept override { bend_.setTarget(semitones); }
    void setPedal(Pedal pedal, float value) noexcept override;
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    int32_t shedVoices(int32_t count) noexcept override;
    bool isSilent() const noexcept override { return activeVoices_ == 0; }
    int32_t activeVoices() const noexcept override { return activeVoices_; }
    float keyLevel(int32_t key) const noexcept override;

private:
    SynthSettings readSettings() noexcept;
    void enforcePolyphony() noexcept;
    double keyFrequency(int32_t key) const noexcept;
    /** Advances the shared LFO by one block. */
    float nextLfoValue(int32_t shape) noexcept;
    /** Hands the sounding mono voice to `key`. */
    void moveMonoVoice(int32_t key, float velocity, bool retrigger) noexcept;
    int32_t latestHeldKey() const noexcept;

    const ParameterStore& params_;
    double fs_;
    std::array<SynthVoice, kNumKeys> voices_{};
    std::array<bool, kNumKeys> held_{};
    std::array<bool, kNumKeys> sustained_{};  ///< Released while the pedal is down.
    std::array<uint32_t, kNumKeys> pressOrder_{};  ///< When each key went down, for last-note priority.
    std::array<float, kNumKeys> pressVelocity_{};
    uint32_t pressCount_ = 0;
    int32_t monoKey_ = -1;  ///< The key the mono voice is sounding on.
    double lastHz_ = 0.0;   ///< Where the next note glides from.
    BendGlide bend_;
    size_t panSlot_ = 0;
    float sustain_ = 0.0f;
    float tempo_ = 120.0f;
    double lfoPhase_ = 0.0;
    float lfoHeld_ = 0.0f, lfoSmooth_ = 0.0f;  ///< Sample and hold, and the slew on stepped shapes.
    uint32_t lfoNoise_ = 0x1234567u;
    float tremolo_ = 1.0f;
    int32_t activeVoices_ = 0;
};

}  // namespace hk

/**
 * @file Synthesizer.h
 * @brief Subtractive synthesizer: pads, strings, brass, choirs, basses and leads.
 *
 * One SynthVoice per key, a shared LFO, and the sustain pedal holding released notes. Unlike the
 * modelled instruments there is nothing physical to calibrate, so its levels come from the preset
 * library (tools/analysis/preset_levels.py).
 */
#pragma once

#include <array>

#include "core/Parameters.h"
#include "instruments/Instrument.h"
#include "instruments/synth/SynthVoice.h"

namespace hk {

class Synthesizer final : public Instrument {
public:
    Synthesizer(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setPedal(Pedal pedal, float value) noexcept override;
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    bool isSilent() const noexcept override { return activeVoices_ == 0; }
    int32_t activeVoices() const noexcept override { return activeVoices_; }
    float keyLevel(int32_t key) const noexcept override;

private:
    SynthSettings readSettings() noexcept;
    void enforcePolyphony() noexcept;

    const ParameterStore& params_;
    double fs_;
    std::array<SynthVoice, kNumKeys> voices_{};
    std::array<bool, kNumKeys> held_{};
    std::array<bool, kNumKeys> sustained_{};  ///< Released while the pedal is down.
    float sustain_ = 0.0f;
    double lfoPhase_ = 0.0;
    float tremolo_ = 1.0f;
    int32_t activeVoices_ = 0;
};

}  // namespace hk

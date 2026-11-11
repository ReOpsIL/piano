/**
 * @file ElectricPiano.h
 * @brief Electro-mechanical piano instrument (tine or reed generator + amplifier).
 *
 * One EpVoice per key; the sustain pedal lifts all dampers. The summed pickup
 * signal is mono, as in the real instruments. Chain:
 *   pickups -> preamp (drive, tone, cabinet) -> phaser -> tremolo / auto-pan (stereo)
 *   [crossfaded with a rotary speaker] -> chorus -> tape echo -> shared room.
 */
#pragma once

#include <array>

#include "core/Parameters.h"
#include "dsp/PitchBend.h"
#include "dsp/Simd.h"
#include "fx/EffectsRack.h"
#include "instruments/Instrument.h"
#include "instruments/organ/RotarySpeaker.h"
#include "instruments/electric/EpAmp.h"
#include "instruments/electric/EpVoice.h"

namespace hk {

class ElectricPiano final : public Instrument {
public:
    ElectricPiano(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setTempo(float bpm) noexcept override { tempo_ = bpm; }
    void setPitchBend(float semitones) noexcept override { bend_.setTarget(semitones); }
    void setPedal(Pedal pedal, float value) noexcept override;
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    int32_t shedVoices(int32_t count) noexcept override;
    /// ~2.7 s after the last voice, and only once any echo repeats have faded.
    bool isSilent() const noexcept override { return silentBlocks_ > 2000 && effects_.echoLevel() < 1e-5f; }
    int32_t activeVoices() const noexcept override { return activeVoices_; }
    float keyLevel(int32_t key) const noexcept override;

private:
    void enforcePolyphony() noexcept;

    const ParameterStore& params_;
    std::array<EpVoice, kNumKeys> voices_{};
    std::array<bool, kNumKeys> held_{};
    std::array<float, kNumKeys> damper_{};
    EpAmp amp_;
    EffectsRack effects_;
    RotarySpeaker rotary_;
    AlignedBuffer mono_, rotL_, rotR_;
    float sustain_ = 0.0f;
    float tempo_ = 120.0f;
    int32_t activeVoices_ = 0;
    int32_t silentBlocks_ = 1000;
    BendGlide bend_;
    float bendCoefficient_ = 0.0f;  ///< BendGlide's step per block at this rate.
};

}  // namespace hk

/**
 * @file ElectricPiano.h
 * @brief Electro-mechanical piano instrument (tine or reed generator + amplifier).
 *
 * One EpVoice per key; the sustain pedal lifts all dampers. The summed pickup
 * signal is mono, as in the real instruments; stereo comes from the amplifier's
 * auto-pan tremolo and the shared room reverb.
 */
#pragma once

#include <array>

#include "core/Parameters.h"
#include "dsp/Simd.h"
#include "instruments/Instrument.h"
#include "instruments/electric/EpAmp.h"
#include "instruments/electric/EpVoice.h"

namespace hk {

class ElectricPiano final : public Instrument {
public:
    ElectricPiano(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setPedal(Pedal pedal, float value) noexcept override;
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    bool isSilent() const noexcept override { return silentBlocks_ > 200; }
    int32_t activeVoices() const noexcept override { return activeVoices_; }
    float keyLevel(int32_t key) const noexcept override;

private:
    void enforcePolyphony() noexcept;

    const ParameterStore& params_;
    std::array<EpVoice, kNumKeys> voices_{};
    std::array<bool, kNumKeys> held_{};
    std::array<float, kNumKeys> damper_{};
    EpAmp amp_;
    AlignedBuffer mono_;
    float sustain_ = 0.0f;
    int32_t activeVoices_ = 0;
    int32_t silentBlocks_ = 1000;
};

}  // namespace hk

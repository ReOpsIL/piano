/**
 * @file StringVoice.h
 * @brief The vibrating strings of one key.
 *
 * There is exactly one StringVoice per *key* (not per note-on): re-striking a
 * key that is still ringing hits the same physical strings, so the new hammer
 * force is simply added to the existing modal state — exactly like a real
 * piano, including the subtle interaction of a repeated note with its own tail.
 *
 * Lifecycle: idle -> strike() loads the key model's coefficients and queues a
 * force pulse -> render() each block (pulse first, then free vibration, dampers
 * applied per block) -> becomes idle when its energy falls below the floor.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/Simd.h"
#include "model/Hammer.h"
#include "model/KeyModel.h"
#include "voice/ModalKernel.h"

namespace hk {

class StringVoice {
public:
    /** Allocates mode storage for the worst-case key. Not real-time safe. */
    void prepare(double sampleRate);

    /**
     * Strikes the strings.
     * @param model     Current key model (coefficients are copied if the voice was idle).
     * @param pulse     Hammer force pulse for this strike.
     * @param unaCorda  Soft-pedal amount 0..1: weight removed from the last string.
     * @param generation Model generation, used to refresh coefficients of idle voices.
     */
    void strike(const KeyModel& model, const ForcePulse& pulse, float unaCorda, uint32_t generation) noexcept;

    /**
     * Renders one block (<= kMaxKernelFrames) of the bridge force signal, *accumulating* into `out`.
     * @param damperEngagement 0 (damper lifted) ... 1 (fully resting on the strings).
     * @param damperStrength   Damper efficiency multiplier.
     */
    void render(float* out, int32_t frames, float damperEngagement, float damperStrength) noexcept;

    /** Starts a fast fade-out (voice stealing / all-notes-off). */
    void kill() noexcept { killing_ = true; }

    bool active() const noexcept { return active_; }
    bool killing() const noexcept { return killing_; }
    int32_t keyIndex() const noexcept { return keyIndex_; }
    float pan() const noexcept { return pan_; }

    /** Vibrational energy after the last block (arbitrary units, for culling/stealing/meters). */
    float energy() const noexcept { return energy_; }

private:
    void loadCoefficients(const KeyModel& model) noexcept;

    AlignedBuffer zr_, zi_, ar_, ai_, cr_, ci_, damperRate_;
    float invSampleRate_ = 1.0f / 48000.0f;
    int32_t padded_ = 0;
    int32_t keyIndex_ = -1;
    uint32_t generation_ = 0;
    float pan_ = 0.0f;
    bool active_ = false;
    bool killing_ = false;
    float energy_ = 0.0f;

    /// Pending hammer force (pulses of overlapping strikes are summed).
    std::array<float, 2 * ForcePulse::kCapacity> force_{};
    int32_t forcePos_ = 0;
    int32_t forceLen_ = 0;
};

}  // namespace hk

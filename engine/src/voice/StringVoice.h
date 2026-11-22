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

#include "dsp/Filters.h"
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
     * Adds longitudinal vibration / phantom partials to a rendered block (in place).
     * Tension in a vibrating string grows with the *square* of its transverse motion, so the
     * bridge also receives components at sum frequencies of the partials (phantom partials)
     * and the string's longitudinal resonances ring — the clang of a piano bass. The motion is
     * normalised by the key's output gain first, so the strength depends on how hard the key
     * was played (quadratically), not on the loudness voicing.
     * @param amount The "phantom" parameter, 0..1.
     */
    void addPhantom(float* block, int32_t frames, float amount) noexcept;

    /**
     * Renders one block (<= kMaxKernelFrames) of the bridge force signal, *accumulating* into `out`.
     * @param damperEngagement 0 (damper lifted) ... 1 (fully resting on the strings).
     * @param damperStrength   Damper efficiency multiplier.
     * @param drive            Bridge motion caused by the *other* sounding keys (two-way string
     *                         coupling), already scaled; null when coupling is off.
     */
    void render(float* out, int32_t frames, float damperEngagement, float damperStrength,
                const float* drive = nullptr) noexcept;

    /**
     * Removes the quasi-static part of the bridge force from a rendered block (in place).
     * While the hammer presses the string, every mode deflects statically and the bridge
     * feels a slow push well below the fundamental. Through the soundboard's long low modes
     * that push became a ringing "boing" under treble notes (the separate Knock control models
     * the real hammer/key-bed thump). A 2nd-order high-pass at half the fundamental removes it
     * without touching the partials.
     */
    void removeQuasiStatic(float* block, int32_t frames) noexcept {
        for (int32_t n = 0; n < frames; ++n) block[n] = highpass_.process(block[n]);
    }

    /** Starts a fast fade-out (voice stealing / all-notes-off). */
    void kill() noexcept { killing_ = true; }

    bool active() const noexcept { return active_; }
    bool killing() const noexcept { return killing_; }
    int32_t keyIndex() const noexcept { return keyIndex_; }
    float pan() const noexcept { return pan_; }

    /** Linear output gain of the loaded key model (bridge force -> output units, incl. voicing trim). */
    float outputGain() const noexcept { return outputGain_; }

    /** Vibrational energy after the last block (arbitrary units, for culling/stealing/meters). */
    float energy() const noexcept { return energy_; }

private:
    void loadCoefficients(const KeyModel& model) noexcept;

    AlignedBuffer zr_, zi_, ar_, ai_, cr_, ci_, damperRate_, dr_, di_;
    float invSampleRate_ = 1.0f / 48000.0f;
    Biquad highpass_;
    // Non-linear (longitudinal) stage, copied from the key model.
    float outputGain_ = 1.0f, phantomWeight_ = 0.0f, phantomBroadband_ = 0.0f;
    std::array<float, 2> longAr_{}, longAi_{}, longC_{}, longZr_{}, longZi_{};
    DcBlocker squareDc_;
    int32_t padded_ = 0;
    int32_t keyIndex_ = -1;
    uint32_t generation_ = 0;
    float pan_ = 0.0f;
    bool active_ = false;
    bool killing_ = false;
    float energy_ = 0.0f;
    float peakEnergy_ = 0.0f;  ///< Since the last strike; voices end 70 dB below it.

    /// Pending hammer force (pulses of overlapping strikes are summed).
    std::array<float, 2 * ForcePulse::kCapacity> force_{};
    int32_t forcePos_ = 0;
    int32_t forceLen_ = 0;
};

}  // namespace hk

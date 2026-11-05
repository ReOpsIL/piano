/**
 * @file SympatheticBank.h
 * @brief Sympathetic resonance of all undamped strings.
 *
 * With the sustain pedal down (or keys silently held) every undamped string
 * picks up energy from the bridge at its own partial frequencies, producing
 * the characteristic "halo" of a pedalled piano. Each key contributes the
 * in-phase unison mode of its lowest partials (KeyModel::sympathetic), driven
 * by the summed bridge signal of all sounding strings.
 *
 * Keys whose strings are already sounding as a StringVoice are excluded (their
 * own vibration is modelled in full there), and fully damped silent keys are
 * skipped entirely, so the cost is proportional to what is actually open.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/Simd.h"
#include "model/KeyModel.h"

namespace hk {

class SympatheticBank {
public:
    /** Allocates state for all 88 keys. Not real-time safe. */
    void prepare();

    /** Copies the resonator coefficients of a newly published model (audio thread, cheap). */
    void setModel(const ModelSet& models) noexcept;

    void reset() noexcept;

    /**
     * Processes one block.
     * @param drive         Bridge signal driving the resonators (already scaled by the user gain).
     * @param damper        Damper engagement per key (0 lifted ... 1 resting).
     * @param voiceActive   Per key: true if a StringVoice already represents the strings.
     * @param out           Accumulates the resonance per key into the bridge bus, panned (L, R).
     */
    void process(const float* drive, int32_t frames, const std::array<float, 88>& damper,
                 const std::array<bool, 88>& voiceActive, float damperStrength, float* outL, float* outR,
                 float width) noexcept;

    /** Number of keys processed in the last block (diagnostics). */
    int32_t openKeys() const noexcept { return openKeys_; }

private:
    struct KeyState {
        AlignedBuffer zr, zi, ar, ai, cr, ci, damperRate;
        int32_t padded = 0;
        float energy = 0.0f;
        float pan = 0.0f;
    };
    std::array<KeyState, 88> keys_{};
    int32_t openKeys_ = 0;
};

}  // namespace hk

/**
 * @file ScannerVibrato.h
 * @brief Scanner vibrato / chorus of the tonewheel organ.
 *
 * The original is a capacitive scanner sweeping along a tapped LC delay line
 * at ~7 Hz: the output is the signal at a periodically moving delay, which
 * shifts its pitch up and down (vibrato). In chorus mode the vibrato is mixed
 * with the dry signal, producing the characteristic shimmering beat. Modelled
 * as a modulated fractional delay with the three classic depths.
 */
#pragma once

#include <cstdint>

#include "dsp/DelayLine.h"
#include "dsp/Filters.h"

namespace hk {

class ScannerVibrato {
public:
    void prepare(double sampleRate);
    void reset() noexcept;
    /** mode: 0 off, 1-3 vibrato V1-V3, 4-6 chorus C1-C3. */
    void setMode(int32_t mode) noexcept { mode_ = mode; }
    void process(float* buffer, int32_t frames) noexcept;

private:
    double fs_ = 48000.0;
    int32_t mode_ = 0;
    DelayLine delay_;
    double phase_ = 0.0;
    SmoothedValue depth_;  ///< Peak delay deviation in samples (smoothed when switching).
    SmoothedValue wet_;    ///< 1 = vibrato only, 0.5 = chorus.
    OnePoleLowpass lineFilter_;  ///< The LC line rolls off the top end slightly.
};

}  // namespace hk

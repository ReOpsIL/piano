/**
 * @file EpAmp.h
 * @brief Electric piano amplifier: preamp drive, tone stack, cabinet and tremolo / auto-pan.
 *
 * Chain: DC block -> soft asymmetric tube-style drive (unity small-signal gain,
 * so the knob adds saturation rather than level) -> bass/treble shelves ->
 * fixed cabinet voicing (low-mid presence, speaker roll-off) [processPreamp] -> tremolo
 * [processTremolo]; the electric piano inserts its effects between the two. The
 * tremolo either modulates the volume (mono) or pans between two speakers in
 * antiphase (the stereo "suitcase" vibrato).
 */
#pragma once

#include <cstdint>

#include "dsp/Filters.h"

namespace hk {

struct EpAmpSettings {
    float drive = 0.12f;
    float bassDb = 0.0f;
    float trebleDb = 0.0f;
    float tremoloDepth = 0.0f;
    float tremoloRateHz = 4.5f;
    bool stereoTremolo = true;
    float width = 1.0f;
};

class EpAmp {
public:
    void prepare(double sampleRate);
    void reset() noexcept;
    void setSettings(const EpAmpSettings& s) noexcept;
    /** Preamp stage in place: DC block, drive, tone stack, cabinet voicing. */
    void processPreamp(float* mono, int32_t frames) noexcept;
    /** Tremolo / auto-pan stage: mono in, stereo out. */
    void processTremolo(const float* mono, float* left, float* right, int32_t frames) noexcept;

private:
    double fs_ = 48000.0;
    EpAmpSettings settings_{};
    float currentBass_ = 1e9f, currentTreble_ = 1e9f;
    DcBlocker dc_;
    Biquad bass_, treble_, presence_, cabinet_;
    SmoothedValue drive_, depth_;
    double phase_ = 0.0;
};

}  // namespace hk

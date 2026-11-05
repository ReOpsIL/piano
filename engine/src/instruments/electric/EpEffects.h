/**
 * @file EpEffects.h
 * @brief The classic electric-piano effects: phaser, stereo chorus, tape-style delay.
 *
 * Much of the famous tine-piano sound of records comes from these boxes rather than from the
 * instrument itself:
 *  - Phaser: six first-order all-pass stages swept by a slow LFO (exponentially, 200 Hz - 3 kHz)
 *    with feedback, mixed with the dry signal so the moving notches "swoosh" (70s pop/funk).
 *  - Chorus: two bucket-brigade style modulated delays (7 ms +- 2.5 ms, LFOs in quadrature) on
 *    the left and right, with the dark top end of BBD chips (80s ballads, neo-soul).
 *  - Delay: stereo ping-pong with band-limited, slightly wobbling repeats (tape echo).
 * All parameters are live and smoothed.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/DelayLine.h"
#include "dsp/Filters.h"

namespace hk {

struct EpEffectSettings {
    float phaser = 0.0f;        ///< 0..1 depth/mix.
    float phaserRateHz = 0.5f;
    float chorus = 0.0f;        ///< 0..1 mix.
    float chorusRateHz = 0.6f;
    float delay = 0.0f;         ///< 0..1 wet level.
    float delayMs = 375.0f;
    float delayFeedback = 0.35f;
};

class EpEffects {
public:
    void prepare(double sampleRate);
    void reset() noexcept;
    void setSettings(const EpEffectSettings& s) noexcept { settings_ = s; }

    /** Phaser on the mono signal (before the stereo stages). */
    void processPhaser(float* mono, int32_t frames) noexcept;
    /** Chorus and delay on the stereo signal, in place. */
    void processStereo(float* left, float* right, int32_t frames) noexcept;

private:
    double fs_ = 48000.0;
    EpEffectSettings settings_{};
    // Phaser.
    std::array<float, 6> apState_{};
    float phaserFeedback_ = 0.0f;
    double phaserPhase_ = 0.0;
    SmoothedValue phaserMix_;
    // Chorus.
    DelayLine chorusL_, chorusR_;
    double chorusPhase_ = 0.0;
    OnePoleLowpass chorusToneL_, chorusToneR_;
    SmoothedValue chorusMix_;
    // Delay.
    DelayLine echoL_, echoR_;
    Biquad echoLowL_, echoLowR_, echoHighL_, echoHighR_;
    SmoothedValue echoMix_, echoTime_;
    double wowPhase_ = 0.0;
};

}  // namespace hk

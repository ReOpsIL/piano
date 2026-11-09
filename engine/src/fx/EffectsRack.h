/**
 * @file EffectsRack.h
 * @brief The effects available on every part: phaser, stereo chorus, tape-style delay.
 *
 * These began as the electric-piano boxes: much of the famous tine-piano sound of records comes
 * from them rather than from the instrument itself. The electric piano still runs its rack inside
 * its own chain (the phaser sits before the amp, as a pedal would); every other instrument runs
 * through the rack its Part owns, which processes the phaser in stereo.
 *
 *  - Phaser: six first-order all-pass stages swept by a slow LFO (exponentially, 200 Hz - 3 kHz)
 *    with feedback, mixed with the dry signal so the moving notches "swoosh" (70s pop/funk).
 *  - Chorus: two bucket-brigade style modulated delays (7 ms +- 2.5 ms, LFOs in quadrature) on
 *    the left and right, with the dark top end of BBD chips (80s ballads, neo-soul).
 *  - Delay: stereo ping-pong with band-limited, slightly wobbling repeats (tape echo).
 * All parameters are live and smoothed.
 *
 * The echo level is a send, applied at the input of the delay rather than at its output. In a
 * steady state the two are the same (the delay is linear), but a send lets repeats already in
 * the delay ring out when the level drops to zero, for example on a patch change.
 */
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

#include "dsp/DelayLine.h"
#include "dsp/Filters.h"

namespace hk {

/**
 * Echo time in ms, from the Echo Sync control. Choice 0 keeps `freeMs`; the others are 1/4, dotted
 * 1/8, 1/8, triplet 1/8 and 1/16 of the shared tempo.
 */
inline float echoMilliseconds(float sync, float freeMs, float bpm) noexcept {
    static constexpr float kBeats[6] = {0.0f, 1.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f};
    const auto choice = static_cast<int>(sync);
    return choice <= 0 || choice > 5 ? freeMs : 60000.0f * kBeats[choice] / bpm;
}

struct EffectSettings {
    float phaser = 0.0f;        ///< 0..1 depth/mix.
    float phaserRateHz = 0.5f;
    float chorus = 0.0f;        ///< 0..1 mix.
    float chorusRateHz = 0.6f;
    float delay = 0.0f;         ///< 0..1 wet level.
    float delayMs = 375.0f;
    float delayFeedback = 0.35f;
};

class EffectsRack {
public:
    void prepare(double sampleRate);
    void reset() noexcept;
    void setSettings(const EffectSettings& s) noexcept { settings_ = s; }

    /** Phaser on a mono signal (the electric piano, before its stereo stages). */
    void processPhaser(float* mono, int32_t frames) noexcept;
    /** Phaser on a stereo signal, with both channels swept by the same LFO. */
    void processPhaser(float* left, float* right, int32_t frames) noexcept;
    /** Chorus and delay on the stereo signal, in place. */
    void processStereo(float* left, float* right, int32_t frames) noexcept;

    /** True when every effect is off and no echo remains, so processing can be skipped. */
    bool idle() const noexcept;
    /**
     * Largest sample that may still be in the echo, to tell when the repeats have died away.
     *
     * One quiet block says nothing: the delay holds up to a second, and between two repeats of a
     * short note its outputs are silent while the next repeat is still on its way. So this is the
     * peak of everything that went into or came out of the delay over at least one full pass
     * through it, and it falls to zero only after the delay has been silent for that long.
     */
    float echoLevel() const noexcept { return std::max(echoPeak_, echoPeakBefore_); }

private:
    /** All-pass coefficient at the current LFO position; advances the LFO one sample. */
    float nextPhaserCoefficient(double increment) noexcept;

    double fs_ = 48000.0;
    EffectSettings settings_{};
    // Phaser.
    std::array<float, 6> apState_{}, apStateR_{};
    float phaserFeedback_ = 0.0f, phaserFeedbackR_ = 0.0f;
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
    // Peak in the delay over the current window and the one before it. A window is as long as the
    // delay line, so the two together always cover what the line can still hold.
    float echoPeak_ = 0.0f, echoPeakBefore_ = 0.0f;
    int32_t echoWindow_ = 1;       ///< Frames in a window.
    int32_t echoWindowPos_ = 0;
};

}  // namespace hk

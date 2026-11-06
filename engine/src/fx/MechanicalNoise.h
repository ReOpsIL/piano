/**
 * @file MechanicalNoise.h
 * @brief Synthesised action noises: hammer/key-bed knock, damper and pedal sounds.
 *
 * Real pianos are not silent machines: every strike produces a short knock
 * (hammer shank, key hitting the key bed) that excites the soundboard
 * directly; dampers make a soft felt "thud" when they land, and the sustain
 * pedal thumps and lifts all dampers at once. These sounds are tiny but the
 * ear relies on them for realism. Each noise is a short event built from a
 * damped low sine (structural thump) plus filtered, enveloped noise.
 *
 * Output is added to the bridge bus *before* the soundboard convolution, so
 * the noises are coloured by the same soundboard as the strings.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/Filters.h"
#include "dsp/Random.h"

namespace hk {

class MechanicalNoise {
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    /** Hammer and key-bed knock for a strike (velocity 0..1). */
    void triggerKnock(float pan, float velocity, float level) noexcept;
    /** Strength of a knock: also how hard a strike shakes the case (see CaseBody). */
    static float knockStrength(float velocity, float level) noexcept;
    /** Damper felt landing on the strings at key release. */
    void triggerDamper(float pan, float level) noexcept;
    /** Sustain pedal pressed (lifting all dampers) or released. */
    void triggerPedal(bool down, float level) noexcept;

    /**
     * The low thump goes to `caseL` and `caseR`: the rim and key-bed radiate it directly, so it must
     * not pass through the soundboard's high-pass.
     *
     * Renders active events, accumulating into the stereo bridge bus and the mono
     * sympathetic drive (pedal noise really does excite the open strings).
     */
    void process(float* outL, float* outR, float* mono, float* caseL, float* caseR, int32_t frames) noexcept;

private:
    struct Event {
        bool active = false;
        int32_t age = 0;
        int32_t length = 0;
        float gainL = 0, gainR = 0;
        // Damped sine ("thump").
        float sineAmp = 0, sinePhase = 0, sineInc = 0, sineDecay = 1, sineEnv = 1;
        // Filtered noise.
        float noiseAmp = 0, noiseAttack = 0.001f, noiseDecay = 1, noiseEnv = 0, noiseRise = 0;
        Biquad filter;
    };

    Event& allocate() noexcept;
    void setPan(Event& e, float pan) noexcept;

    double fs_ = 48000.0;
    std::array<Event, 24> events_{};
    Random rng_{0xA11CEull};
};

}  // namespace hk

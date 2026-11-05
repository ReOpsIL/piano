/**
 * @file RotarySpeaker.h
 * @brief Rotating-horn / rotating-drum speaker cabinet simulation.
 *
 * The cabinet splits the signal at ~800 Hz: treble goes to a rotating horn
 * (radius ~15 cm), bass to a rotating drum/baffle. Rotation makes three things
 * happen at each microphone, all modelled here:
 *   - Doppler shift: the path length to the mic changes periodically
 *     (modulated fractional delay, +-0.4 ms for the horn);
 *   - amplitude modulation: the horn beams sound, so level and brightness
 *     follow the horn's direction (directivity gain + moving low-pass);
 *   - cabinet reflections: sound leaving the back of the horn reflects off the
 *     cabinet and reaches the mic later, with the opposite rotation phase.
 * The rotors have real inertia: the horn reaches full speed in ~1 s, the
 * heavy drum takes several seconds, which produces the famous speed-up and
 * slow-down swirl. Two microphones on either side of the cabinet give stereo.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/DelayLine.h"
#include "dsp/Filters.h"

namespace hk {

struct RotarySettings {
    int32_t speed = 0;          ///< 0 slow (chorale), 1 fast (tremolo), 2 stop (brake).
    float mix = 1.0f;           ///< 0 = stationary amp, 1 = rotary only.
    float balance = 0.0f;       ///< -1 drum only ... +1 horn only.
    float micDistance = 0.4f;   ///< 0 close ... 1 far.
    float width = 1.0f;
};

class RotarySpeaker {
public:
    void prepare(double sampleRate);
    void reset() noexcept;
    void setSettings(const RotarySettings& s) noexcept { settings_ = s; }
    /** Mono in, stereo out. */
    void process(const float* in, float* left, float* right, int32_t frames) noexcept;

    /** Current horn speed in rotations per second (for diagnostics/tests). */
    double hornRps() const noexcept { return hornSpeed_ / 6.283185307179586; }
    double drumRps() const noexcept { return drumSpeed_ / 6.283185307179586; }

private:
    struct Mic {
        float angle = 0.0f;  ///< Position around the cabinet (radians).
        OnePoleLowpass hornShade, reflectionShade;
    };

    double fs_ = 48000.0;
    RotarySettings settings_{};
    Biquad lowA_, lowB_, highA_, highB_;  ///< Linkwitz-Riley 4th-order crossover.
    Biquad hornResonance_;
    DelayLine hornDelay_, drumDelay_;
    std::array<Mic, 2> mics_{};
    double hornAngle_ = 0.0, drumAngle_ = 1.3;
    double hornSpeed_ = 0.0, drumSpeed_ = 0.0;  ///< rad/s
};

}  // namespace hk

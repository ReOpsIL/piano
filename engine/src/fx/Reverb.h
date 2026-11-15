/**
 * @file Reverb.h
 * @brief Stereo feedback-delay-network room reverberator.
 *
 * Topology (Jot / Stautner-Puckette style):
 *   input -> pre-delay -> 4 series allpass diffusers -> 8-line FDN
 *   with a Householder feedback matrix, per-line absorbent shelves (a shorter
 *   RT60 above a few kilohertz, set by damping) and slow delay-length modulation to avoid
 *   metallic ringing. Left/right outputs tap alternate lines with
 *   alternating signs for decorrelation.
 *
 * All parameters are live: delay lengths glide smoothly when the room size
 * changes, so there are no clicks.
 */
#pragma once

#include <array>

#include "dsp/DelayLine.h"
#include "dsp/Filters.h"

namespace hk {

struct ReverbSettings {
    float size = 0.5f;        ///< 0 (small room) ... 1 (hall).
    float decaySec = 2.2f;    ///< RT60 at low/mid frequencies.
    float damping = 0.5f;     ///< 0 (bright) ... 1 (very absorbent).
    float predelayMs = 12.0f;
    int32_t type = 0;         ///< 0 room, 1 plate, 2 chamber, 3 spring.
};

class Reverb {
public:
    /** Allocates delay memory for the given sample rate. Not real-time safe. */
    void prepare(double sampleRate);

    void reset() noexcept;

    /** Updates parameters (audio thread, once per block). */
    void setSettings(const ReverbSettings& s) noexcept;

    /** Produces the 100% wet signal for one block. */
    void process(const float* inL, const float* inR, float* outL, float* outR, size_t frames) noexcept;

private:
    static constexpr int kLines = 8;
    static constexpr int kDiffusers = 4;
    static constexpr int kSpringStages = 24;

    struct Allpass {
        DelayLine delay;
        size_t length = 1;
        float gain = 0.6f;
        float process(float x) noexcept {
            const float d = delay.read(length);
            const float v = x + gain * d;
            delay.push(v);
            return d - gain * v;
        }
    };

    void updateLineGains() noexcept;

    double fs_ = 48000.0;
    ReverbSettings settings_{};
    DelayLine predelay_;
    std::array<Allpass, kDiffusers> diffusers_{};
    std::array<DelayLine, kLines> lines_{};
    std::array<float, kLines> baseLengthMs_{};
    std::array<float, kLines> currentLength_{};  ///< Smoothed, in samples.
    std::array<float, kLines> targetLength_{};
    std::array<float, kLines> feedbackGain_{};   ///< Broadband per-line gain for RT60.
    std::array<float, kLines> shelfGain_{};      ///< Absorbent shelf: gain above the corner, relative.
    std::array<float, kLines> lpState_{};        ///< The shelf's low band.
    float shelfCoeff_ = 0.28f;                   ///< One-pole coefficient of the shelf's corner.
    std::array<float, kLines> modPhase_{};
    std::array<float, kLines> modRate_{};
    float predelaySamples_ = 0.0f;
    float diffusion_ = 0.62f;
    float hfScale_ = 1.0f;
    std::array<float, kSpringStages> springL_{}, springR_{};  ///< Allpass chain states.
    float springCoefficient_ = 0.0f;
    float lengthSmoothing_ = 0.999f;
};

}  // namespace hk

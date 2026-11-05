/**
 * @file Ambience.h
 * @brief Environmental sound generated in real time: rain, wind, ocean, room tone and vinyl.
 *
 * Nothing here is a recording. Natural textures are mostly shaped noise, so each scene is a small
 * model of how its sound is made:
 *  - Rain is a soft bed plus individual drops, each a tiny decaying resonance. The drops, not the
 *    hiss, are what make it read as rain.
 *  - Wind is noise through resonances that a slow random walk moves, the way gusts change the
 *    turbulence around an obstacle.
 *  - Ocean is low noise under swells of irregular length, opening up as each wave breaks.
 *  - Room tone is the rumble and faint mains hum of a quiet building.
 *  - Vinyl is surface hiss and low rumble with random crackle.
 *
 * Left and right use independent noise, so scenes stay wide. Ambience is mixed before the room, so it shares the patch's space. It is a patch-wide
 * sound like Room and Output, plays with no keys held, and is skipped completely while off.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/Filters.h"
#include "dsp/Random.h"

namespace hk {

struct AmbienceSettings {
    int32_t scene = 0;    ///< 0 off, 1 rain, 2 wind, 3 ocean, 4 room, 5 vinyl.
    float level = 0.5f;   ///< 0..1.
    float tone = 0.0f;    ///< -1 dark .. +1 bright.
    float motion = 0.5f;  ///< 0..1: how busy the scene is (rain density, gustiness, ...).
};

class Ambience {
public:
    void prepare(double sampleRate);

    /** Adds the scene to a stereo block. Does nothing while off. */
    void process(float* left, float* right, int32_t frames, const AmbienceSettings& s) noexcept;

private:
    /** One raindrop or crackle: a decaying resonance. */
    struct Drop {
        float re = 0.0f, im = 0.0f;
        float cosine = 1.0f, sine = 0.0f;  ///< Rotation per sample, scaled by the decay.
        float left = 0.0f, right = 0.0f;
        bool active = false;
    };

    /** A second-order state-variable band-pass, tuned per block. */
    struct Band {
        float low = 0.0f, band = 0.0f, f = 0.1f, q = 1.0f;
        float process(float x) noexcept {
            low += f * band;
            const float high = x - low - q * band;
            band += f * high;
            return band;
        }
    };

    float noise(size_t channel) noexcept;
    void startDrop(float hz, float decaySeconds, float gain, float pan) noexcept;
    void selectScene(const AmbienceSettings& s) noexcept;
    float blockMotion(float rate, float amount) noexcept;
    float tickDrops(float& right) noexcept;

    static constexpr size_t kDrops = 24;

    double fs_ = 48000.0;
    Random rng_{0xA3B1E7ull};
    int32_t scene_ = 0;
    float gain_ = 0.0f;
    std::array<float, 2> brown_{}, pinkA_{}, pinkB_{}, pinkC_{};
    std::array<Band, 2> bandA_{}, bandB_{};
    OnePoleLowpass toneL_, toneR_;
    DcBlocker hissL_, hissR_;  ///< Used as a gentle high-pass for the hiss.
    std::array<Drop, kDrops> drops_{};
    size_t nextDrop_ = 0;
    float walk_ = 0.5f, walkTarget_ = 0.5f;  ///< Slow random motion, 0..1.
    double swellPhase_ = 0.0, swellRate_ = 0.1;
    double humPhase_ = 0.0;
};

}  // namespace hk

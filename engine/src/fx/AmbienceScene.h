/**
 * @file AmbienceScene.h
 * @brief One environmental sound generated in real time.
 *
 * Nothing here is a recording. Natural textures are mostly shaped noise plus a few characteristic
 * events, so each scene is a small model of how its sound is made. The events are what make a
 * scene believable: filtered noise alone reads as "hiss", and it is the drops, pops, chirps and
 * passing cars that tell the ear what it is hearing.
 *  - Rain: a soft bed plus individual drops, each a tiny decaying resonance.
 *  - Wind: noise through resonances moved by a slow random walk, like gusts around an obstacle.
 *  - Ocean: low noise under swells of irregular length, opening up as each wave breaks.
 *  - Room: the rumble and faint mains hum of a quiet building.
 *  - Vinyl: surface hiss and low rumble with random crackle.
 *  - Storm: heavy rain with distant thunder, a slow fluttering surge of very low noise.
 *  - Stream: air bubbles in water. A bubble rings at a pitch set by its size, and that pitch rises
 *    as it nears the surface, which is why running water "babbles".
 *  - Fire: a low flickering roar with sharp pops of escaping gas.
 *  - Forest: rustling leaves and birds, whose calls are short gliding whistles.
 *  - Night: crickets. Each chirp is a few fast pulses of one high pitch, repeated steadily.
 *  - Cave: slow water drips in a space with long, dark echoes.
 *  - City: distant traffic with cars passing across the stereo field.
 *  - Cafe: a murmur of voices with no words, made of noise through moving vocal formants, and the
 *    occasional clink of a cup.
 *
 * Left and right use independent noise, so scenes stay wide. All state is fixed in size, so the
 * audio thread never allocates.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/DelayLine.h"
#include "dsp/Filters.h"
#include "dsp/Random.h"

namespace hk {

/** Number of scenes, including "off". Matches the labels of the scene parameters. */
inline constexpr int32_t kNumAmbienceScenes = 14;

class AmbienceScene {
public:
    void prepare(double sampleRate, uint64_t seed);

    /** True while `scene` is on, or the previous scene is still fading out. */
    bool running(int32_t scene) const noexcept { return scene != 0 || scene_ != 0; }

    /**
     * Adds a stereo block of the scene. A change of `scene` fades the old one out first.
     * @param tone    -1 dark .. +1 bright.
     * @param motion  0..1: how busy the scene is (rain density, gustiness, wave length, ...).
     */
    void process(float* left, float* right, int32_t frames, int32_t scene, float level, float tone,
                 float motion) noexcept;

private:
    /** One raindrop, bubble or crackle: a decaying resonance that may glide up. */
    struct Drop {
        float re = 0.0f, im = 0.0f;
        float cosine = 1.0f, sine = 0.0f;  ///< Rotation per sample, scaled by the decay.
        float omega = 0.0f, decay = 1.0f;
        float sweep = 1.0f;                ///< Pitch ratio per block.
        float left = 0.0f, right = 0.0f;
        bool active = false;
    };

    /** A second-order state-variable band-pass, tuned per block. */
    struct Band {
        float low = 0.0f, band = 0.0f, f = 0.1f, q = 1.0f;
        void tune(float hz, float rate, float damping) noexcept;
        float process(float x) noexcept {
            low += f * band;
            const float high = x - low - q * band;
            band += f * high;
            return band;
        }
    };

    /** A bird singing a short phrase of gliding notes. */
    struct Bird {
        float phase = 0.0f, hz = 3000.0f, targetHz = 3000.0f, baseHz = 3000.0f;
        float env = 0.0f, envTarget = 0.0f;
        float left = 0.0f, right = 0.0f;
        int32_t notesLeft = 0, blocksLeft = 0;
        bool active = false;
    };

    /** A cricket: pulses of one pitch, grouped into chirps. */
    struct Cricket {
        float phase = 0.0f, increment = 0.09f;
        float chirp = 0.0f, chirpIncrement = 0.00005f;
        float left = 0.0f, right = 0.0f;
    };

    /** A car crossing the stereo field. */
    struct Car {
        float position = 0.0f, speed = 0.1f, level = 0.0f;
        bool active = false;
    };

    /** A voice in the murmur of a crowd. */
    struct Talker {
        Band low, high;
        float env = 0.0f, envTarget = 0.0f;
        float left = 0.0f, right = 0.0f;
        int32_t blocksLeft = 0;
    };

    static constexpr size_t kDrops = 32;
    static constexpr size_t kBirds = 3;
    static constexpr size_t kCrickets = 5;
    static constexpr size_t kCars = 3;
    static constexpr size_t kTalkers = 6;

    float noise(size_t channel) noexcept;
    float uniform() noexcept { return static_cast<float>(rng_.uniform()); }
    void startDrop(float hz, float decaySeconds, float gain, float pan, float sweep = 1.0f) noexcept;
    void updateDrops() noexcept;
    float tickDrops(float& right) noexcept;
    void selectScene(int32_t scene, float level) noexcept;
    float walk(float rate, float amount) noexcept;
    void rain(float dropsPerSecond, float blockSeconds) noexcept;
    void updateBirds(float motion, float blockSeconds, float rate) noexcept;
    float tickBirds(float& right, float rate) noexcept;
    float tickCrickets(float& right) noexcept;
    void updateCars(float motion, float blockSeconds, float& gainLeft, float& gainRight) noexcept;
    void updateTalkers(float rate) noexcept;
    float tickTalkers(float excitation, float& right) noexcept;

    double fs_ = 48000.0;
    Random rng_{1};
    int32_t scene_ = 0;
    float gain_ = 0.0f;
    std::array<float, 2> brown_{}, pinkA_{}, pinkB_{}, pinkC_{};
    std::array<Band, 2> bandA_{}, bandB_{};
    OnePoleLowpass toneL_, toneR_;
    DcBlocker hissL_, hissR_;  ///< Used as a gentle high-pass for the hiss.
    std::array<Drop, kDrops> drops_{};
    size_t nextDrop_ = 0;
    std::array<Bird, kBirds> birds_{};
    std::array<Cricket, kCrickets> crickets_{};
    std::array<Car, kCars> cars_{};
    std::array<Talker, kTalkers> talkers_{};
    DelayLine echoL_, echoR_;  ///< The long, dark reflections of a cave.
    float walk_ = 0.5f, walkTarget_ = 0.5f;  ///< Slow random motion, 0..1.
    float thunder_ = 0.0f, thunderDecay_ = 0.999f;
    double swellPhase_ = 0.0, swellRate_ = 0.1;
    double humPhase_ = 0.0;
};

}  // namespace hk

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
 *  - Roof Rain: drops on a roof, whose thuds ring lower than drops on leaves.
 *  - Waterfall: a broad steady roar with a little spray.
 *  - Beach: the ocean's swells with gulls, whose calls fall in pitch and are rich in harmonics.
 *  - Harbour: water lapping at a hull, creaking rope, a bell buoy and a few gulls.
 *  - Snowstorm: wind through narrow resonances, which whistles higher than the Wind scene.
 *  - Far Thunder: thunder alone, slow and low, with no rain.
 *  - Jungle: dense birds and insects over moving leaves.
 *  - Pond: frogs, whose croak is a train of low pulses, with crickets behind them.
 *  - Chimes: tubes struck by the wind. A tube's overtones sit far from harmonic, at 2.76 and 5.4.
 *  - Temple: a large bell far away. Its hum, prime, tierce, quint and nominal ring on separately.
 *  - Train: the double clack of wheels over rail joints above a steady rumble.
 *  - Cabin: the steady broadband roar and low drone inside an airliner.
 *  - Clock: a tick and a tock in a quiet room.
 *  - Radio: static with a narrow band tuning through it and a heterodyne whistle.
 *  - Underwater: heard through water, so very dark, with bubbles rising past.
 *  - Space: slowly moving resonances of noise, with a rare glassy ping. It has no pitch, so it
 *    fits any key.
 *  - Audience: a large room of people waiting, with the odd cough.
 *
 * Chimes and Temple are tuned. The Key control sets what they are tuned to.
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
inline constexpr int32_t kNumAmbienceScenes = 31;

/**
 * The slow parts of a scene (fades, gusts, a bird's glide, the length of a syllable) move once per
 * block, and their rates were tuned by ear with the engine's 64-frame block at this sample rate.
 * A block lasts a quarter as long at 192 kHz, so each rate is converted in `prepare()` to keep the
 * same time in seconds. At this rate the conversion is exact and changes nothing.
 */
inline constexpr double kAmbienceTunedRate = 48000.0;

class AmbienceScene {
public:
    void prepare(double sampleRate, uint64_t seed);

    /** True while `scene` is on, or the previous scene is still fading out. */
    bool running(int32_t scene) const noexcept { return scene != 0 || scene_ != 0; }

    /**
     * Adds a stereo block of the scene. A change of `scene` fades the old one out first.
     * @param tone    -1 dark .. +1 bright.
     * @param motion  0..1: how busy the scene is (rain density, gustiness, wave length, ...).
     * @param detail  0 steady bed only, 0.5 both in full, 1 individual sounds only.
     * @param keySemitones  Transposition of the tuned scenes.
     */
    void process(float* left, float* right, int32_t frames, int32_t scene, float level, float tone,
                 float motion, float detail, float keySemitones) noexcept;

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

    /** A cricket or frog: pulses of one pitch, grouped into chirps or croaks. */
    struct Cricket {
        float phase = 0.0f, increment = 0.09f;
        float chirp = 0.0f, chirpIncrement = 0.00005f;
        float left = 0.0f, right = 0.0f;
    };

    /** What separates one kind of caller from another. */
    struct CallShape {
        float pulseFraction;  ///< One pulse, as a fraction of the chirp period.
        float pulses;         ///< Pulses in a chirp.
        bool harmonics;       ///< A frog's throat adds overtones. A cricket's wing is nearly pure.
    };

    static const CallShape kCricketCall, kFrogCall;

    /** A bird's song, or the falling cry of a gull. */
    enum class BirdKind { Song, Gull };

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
    static constexpr size_t kBirds = 5;
    static constexpr size_t kFewBirds = 3;  ///< One open wood. The jungle takes all of them.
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
    void updateBirds(float motion, float blockSeconds, float rate, BirdKind kind, size_t count) noexcept;
    float tickBirds(float& right, float rate, BirdKind kind) noexcept;
    float tickCallers(std::array<Cricket, 5>& callers, const CallShape& shape, float& right) noexcept;
    float swell(float motion, float blockSeconds) noexcept;
    void rollThunder(float chance, float seconds, float blockSeconds) noexcept;
    void bubbles(float perSecond, float lowHz, float rangeHz, float gain, float blockSeconds) noexcept;
    void strikeChime(float hz, float gain, float pan) noexcept;
    void strikeBell(float hz, float gain, float pan) noexcept;
    void updateCars(float motion, float blockSeconds, float& gainLeft, float& gainRight) noexcept;
    void updateTalkers(float rate) noexcept;
    float tickTalkers(float excitation, float& right) noexcept;

    double fs_ = 48000.0;
    // Per-block rates at the current sample rate (see kAmbienceTunedRate), set in prepare().
    float blockRatio_ = 1.0f;     ///< Length of a block relative to one at the tuned rate.
    float blocksPerTuned_ = 1.0f; ///< Blocks that fit in one block at the tuned rate.
    float fadeStep_ = 0.0f, walkStep_ = 0.0f, sweepCap_ = 0.0f;
    float songGlide_ = 0.0f, gullGlide_ = 0.0f, birdEnvStep_ = 0.0f, talkerEnvStep_ = 0.0f;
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
    std::array<Cricket, kCrickets> frogs_{};
    std::array<Car, kCars> cars_{};
    std::array<Talker, kTalkers> talkers_{};
    DelayLine echoL_, echoR_;  ///< The long, dark reflections of a cave.
    float walk_ = 0.5f, walkTarget_ = 0.5f;  ///< Slow random motion, 0..1.
    float thunder_ = 0.0f, thunderDecay_ = 0.999f;
    float burst_ = 0.0f;       ///< A short burst of noise: a cough.
    double beatClock_ = 0.0;   ///< Seconds into the train's or the clock's cycle.
    int32_t beatStep_ = 0;
    double swellPhase_ = 0.0, swellRate_ = 0.1;
    double humPhase_ = 0.0;
};

}  // namespace hk

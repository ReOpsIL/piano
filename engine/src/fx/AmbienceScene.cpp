/**
 * @file AmbienceScene.cpp
 * @brief The ambient scene models.
 */
#include "fx/AmbienceScene.h"

#include <algorithm>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {
namespace {

enum Scene : int32_t {
    kOff, kRain, kWind, kOcean, kRoom, kVinyl, kStorm, kStream, kFire, kForest, kNight, kCave, kCity, kCafe,
    kRoofRain, kWaterfall, kBeach, kHarbour, kSnowstorm, kFarThunder, kJungle, kPond, kChimes, kTemple, kTrain,
    kCabin, kClock, kRadio, kUnderwater, kSpace, kAudience
};

constexpr float kOutputGain = 0.35f;
// Per block at kAmbienceTunedRate. prepare() converts each to the sample rate in use.
constexpr float kFadeRate = 0.02f;       ///< A scene change fades over about 50 blocks, 67 ms.
constexpr float kWalkStep = 0.004f;      ///< How fast the slow random walk closes on its target.
constexpr float kSongGlide = 0.2f;       ///< A songbird reaches its next pitch within a few blocks.
constexpr float kGullGlide = 0.015f;     ///< A gull's cry falls slowly.
constexpr float kBirdEnvStep = 0.3f;     ///< Rise and fall of one note of a bird.
constexpr float kTalkerEnvStep = 0.02f;  ///< Rise and fall of a syllable.
constexpr float kSweepCap = 1.5f;        ///< Radians per sample: a gliding drop stops rising near 11 kHz.
constexpr int32_t kSyllableBlocks = 60, kSyllableSpread = 120;  ///< A syllable lasts 80 to 240 ms.
constexpr double kHumHz = 50.0;
constexpr float kCaveEchoLeft = 0.23f, kCaveEchoRight = 0.31f;  ///< Seconds.
constexpr float kCaveFeedback = 0.45f, kCaveEchoLevel = 0.6f;
constexpr float kPulseFraction = 0.08f;  ///< A cricket pulse, as a fraction of its chirp period.
constexpr float kPulsesPerChirp = 3.0f;
constexpr float kFrogPulseFraction = 0.012f;
constexpr float kFrogPulses = 14.0f;
constexpr float kUnderwaterCutoff = 0.12f;  ///< Water takes away nearly all the highs.
/**
 * The second band of the Underwater scene: a broad hump near 760 Hz, as a filter coefficient at
 * kAmbienceTunedRate. These are the values a new scene starts with, which is what Underwater had
 * when it was the first scene chosen. It never set them, so after another scene it kept that
 * scene's band (after Jungle, a ring at 6.2 kHz).
 */
constexpr float kUnderwaterBodyF = 0.1f, kUnderwaterBodyDamping = 1.0f;
constexpr float kBirdSilent = 1e-4f;        ///< Below this envelope a bird is not heard, and not computed.
constexpr float kChimeOvertones[] = {1.0f, 2.76f, 5.4f};   ///< Free bending modes of a tube.
constexpr float kChimeLevels[] = {1.0f, 0.35f, 0.12f};
constexpr float kChimeSeconds[] = {1.8f, 0.7f, 0.25f};
constexpr float kChimeNotes[] = {880.0f, 1046.5f, 1174.66f, 1318.51f, 1567.98f, 1760.0f};  ///< A minor pentatonic.
constexpr float kBellPartials[] = {0.5f, 1.0f, 1.19f, 1.5f, 2.0f};  ///< Hum, prime, tierce, quint, nominal.
constexpr float kBellLevels[] = {0.5f, 1.0f, 0.5f, 0.35f, 0.7f};
constexpr float kBellSeconds[] = {8.0f, 5.6f, 4.0f, 3.2f, 2.4f};
constexpr float kBellNotes[] = {220.0f, 164.81f, 146.83f};  ///< A, E and D: a small tower.
constexpr float kBuoyHz = 620.0f;
constexpr float kClackAt[] = {0.0f, 0.13f, 0.5f, 0.63f};    ///< Two pairs of wheels, as shares of a car.

/** Equal-power gains for pan -1..+1. */
inline float panLeft(float pan) noexcept { return std::sqrt(0.5f * (1.0f - pan)); }
inline float panRight(float pan) noexcept { return std::sqrt(0.5f * (1.0f + pan)); }

}  // namespace

const AmbienceScene::CallShape AmbienceScene::kCricketCall{kPulseFraction, kPulsesPerChirp, false};
const AmbienceScene::CallShape AmbienceScene::kFrogCall{kFrogPulseFraction, kFrogPulses, true};

void AmbienceScene::Band::tune(float hz, float rate, float damping) noexcept {
    f = 2.0f * std::sin(static_cast<float>(kPi) * hz / rate);
    q = damping;
}

void AmbienceScene::prepare(double sampleRate, uint64_t seed) {
    fs_ = sampleRate;
    rng_.reseed(seed);
    // A block is shorter at a higher sample rate, so everything that moves once per block takes a
    // smaller step (see kAmbienceTunedRate). Linear steps and chances scale with the block length.
    // Exponential ones keep their time constant.
    blockRatio_ = static_cast<float>(kAmbienceTunedRate / sampleRate);
    blocksPerTuned_ = static_cast<float>(sampleRate / kAmbienceTunedRate);
    fadeStep_ = kFadeRate * blockRatio_;
    walkStep_ = rescaleStep(kWalkStep, blockRatio_);
    songGlide_ = rescaleStep(kSongGlide, blockRatio_);
    gullGlide_ = rescaleStep(kGullGlide, blockRatio_);
    birdEnvStep_ = rescaleStep(kBirdEnvStep, blockRatio_);
    talkerEnvStep_ = rescaleStep(kTalkerEnvStep, blockRatio_);
    sweepCap_ = std::min(kSweepCap * blockRatio_, 3.0f);  // the same pitch in hertz, below Nyquist
    toneL_.setCutoff(9000.0, sampleRate);
    toneR_.setCutoff(9000.0, sampleRate);
    hissL_.setCutoff(500.0, sampleRate);
    hissR_.setCutoff(500.0, sampleRate);
    const auto echoSamples = static_cast<size_t>(0.4 * sampleRate);
    echoL_.allocate(echoSamples);
    echoR_.allocate(echoSamples);
    for (Cricket& cricket : crickets_) {
        const float pan = rng_.bipolar();
        cricket.increment = static_cast<float>((3900.0 + 1400.0 * rng_.uniform()) / sampleRate);
        cricket.chirpIncrement = static_cast<float>((1.4 + 1.6 * rng_.uniform()) / sampleRate);
        cricket.chirp = uniform();
        const float gain = 0.02f + 0.04f * uniform();
        cricket.left = gain * panLeft(pan);
        cricket.right = gain * panRight(pan);
    }
    for (Cricket& frog : frogs_) {
        const float pan = rng_.bipolar();
        frog.increment = static_cast<float>((280.0 + 320.0 * rng_.uniform()) / sampleRate);
        frog.chirpIncrement = static_cast<float>((0.3 + 0.4 * rng_.uniform()) / sampleRate);
        frog.chirp = uniform();
        const float gain = 0.05f + 0.06f * uniform();
        frog.left = gain * panLeft(pan);
        frog.right = gain * panRight(pan);
    }
}

/** Pink-ish noise: three leaky integrators at spread corners, then a little white. */
float AmbienceScene::noise(size_t channel) noexcept {
    const float white = rng_.bipolar();
    pinkA_[channel] = 0.99765f * pinkA_[channel] + 0.0990460f * white;
    pinkB_[channel] = 0.96300f * pinkB_[channel] + 0.2965164f * white;
    pinkC_[channel] = 0.57000f * pinkC_[channel] + 1.0526913f * white;
    brown_[channel] = std::clamp(0.998f * brown_[channel] + 0.03f * white, -3.0f, 3.0f);
    return 0.11f * (pinkA_[channel] + pinkB_[channel] + pinkC_[channel] + 0.1848f * white);
}

void AmbienceScene::startDrop(float hz, float decaySeconds, float gain, float pan, float sweep) noexcept {
    Drop& drop = drops_[nextDrop_];
    nextDrop_ = (nextDrop_ + 1) % kDrops;
    drop.decay = std::exp(-1.0f / (decaySeconds * static_cast<float>(fs_)));
    drop.omega = static_cast<float>(kTwoPi) * hz / static_cast<float>(fs_);
    // The glide is a ratio per block: over a shorter block the pitch moves by a smaller ratio.
    drop.sweep = sweep == 1.0f ? 1.0f : rescaleDecay(sweep, blockRatio_);
    drop.re = 0.0f;
    drop.im = gain;
    drop.cosine = drop.decay * std::cos(drop.omega);
    drop.sine = drop.decay * std::sin(drop.omega);
    drop.left = panLeft(pan);
    drop.right = panRight(pan);
    drop.active = true;
}

/** Once per block: raises the pitch of gliding drops. Too slow a change to need per-sample steps. */
void AmbienceScene::updateDrops() noexcept {
    for (Drop& drop : drops_) {
        if (!drop.active || drop.sweep == 1.0f) continue;
        drop.omega = std::min(drop.omega * drop.sweep, sweepCap_);
        drop.cosine = drop.decay * std::cos(drop.omega);
        drop.sine = drop.decay * std::sin(drop.omega);
    }
}

float AmbienceScene::tickDrops(float& right) noexcept {
    float left = 0.0f;
    for (Drop& drop : drops_) {
        if (!drop.active) continue;
        const float re = drop.cosine * drop.re - drop.sine * drop.im;
        drop.im = drop.sine * drop.re + drop.cosine * drop.im;
        drop.re = re;
        left += re * drop.left;
        right += re * drop.right;
        if (std::abs(re) + std::abs(drop.im) < 1e-5f) drop.active = false;
    }
    return left;
}

void AmbienceScene::selectScene(int32_t scene, float level) noexcept {
    // Scenes differ too much to crossfade cheaply, so fade out, swap, fade in.
    if (scene != scene_) {
        gain_ -= fadeStep_;
        if (gain_ <= 0.0f) {
            gain_ = 0.0f;
            scene_ = scene;
            drops_ = {};
            birds_ = {};
            cars_ = {};
            thunder_ = 0.0f;
            burst_ = 0.0f;
            beatClock_ = 0.0;
            beatStep_ = 0;
            walk_ = walkTarget_ = 0.5f;
            echoL_.clear();
            echoR_.clear();
        }
    } else {
        const float target = scene == kOff ? 0.0f : level * level;  // level is perceptual
        gain_ += std::clamp(target - gain_, -fadeStep_, fadeStep_);
    }
}

/**
 * Advances the slow random walk by one block; returns its position, 0..1.
 * @param rate  Chance of a new target in one block at the tuned rate.
 */
float AmbienceScene::walk(float rate, float amount) noexcept {
    if (uniform() < rate * blockRatio_) walkTarget_ = 0.5f + amount * (uniform() - 0.5f);
    walk_ += walkStep_ * (walkTarget_ - walk_);
    return walk_;
}

void AmbienceScene::rain(float dropsPerSecond, float blockSeconds) noexcept {
    for (float chance = dropsPerSecond * blockSeconds; chance > 0.0f; chance -= 1.0f) {
        if (uniform() < chance) {
            const float hz = 900.0f + 4200.0f * uniform() * uniform();
            const float gain = 0.05f + 0.25f * static_cast<float>(std::pow(rng_.uniform(), 4.0));
            startDrop(hz, 0.002f + 0.006f * uniform(), gain, rng_.bipolar());
        }
    }
}

/** The rise and fall of the waves, 0..1. */
float AmbienceScene::swell(float motion, float blockSeconds) noexcept {
    swellPhase_ += swellRate_ * blockSeconds * kTwoPi;
    if (swellPhase_ > kTwoPi) {
        swellPhase_ -= kTwoPi;
        swellRate_ = (0.06 + 0.07 * motion) * (0.7 + 0.6 * rng_.uniform());  // irregular waves
    }
    const auto rise = static_cast<float>(0.5 * (1.0 - std::cos(swellPhase_)));
    return rise * rise;
}

void AmbienceScene::rollThunder(float chance, float seconds, float blockSeconds) noexcept {
    if (thunder_ < 0.02f && uniform() < chance * blockSeconds) {
        thunder_ = 0.5f + 0.5f * uniform();
        thunderDecay_ = std::exp(-blockSeconds / (seconds * (1.0f + 2.0f * uniform())));
    }
    thunder_ *= thunderDecay_;
}

/** Air in water: each bubble rings, and rises in pitch as it reaches the surface. */
void AmbienceScene::bubbles(float perSecond, float lowHz, float rangeHz, float gain, float blockSeconds) noexcept {
    for (float chance = perSecond * blockSeconds; chance > 0.0f; chance -= 1.0f) {
        if (uniform() < chance) {
            startDrop(lowHz + rangeHz * uniform() * uniform(), 0.008f + 0.02f * uniform(),
                      gain * (0.25f + uniform()), rng_.bipolar() * 0.8f, 1.004f + 0.02f * uniform());
        }
    }
    updateDrops();
}

void AmbienceScene::strikeChime(float hz, float gain, float pan) noexcept {
    for (size_t i = 0; i < std::size(kChimeOvertones); ++i) {
        startDrop(hz * kChimeOvertones[i], kChimeSeconds[i], gain * kChimeLevels[i], pan);
    }
}

void AmbienceScene::strikeBell(float hz, float gain, float pan) noexcept {
    for (size_t i = 0; i < std::size(kBellPartials); ++i) {
        startDrop(hz * kBellPartials[i], kBellSeconds[i], gain * kBellLevels[i], pan);
    }
}

void AmbienceScene::updateBirds(float motion, float blockSeconds, float rate, BirdKind kind, size_t count) noexcept {
    const bool gull = kind == BirdKind::Gull;
    for (size_t index = 0; index < count; ++index) {
        Bird& bird = birds_[index];
        if (!bird.active) {
            // A phrase can end before its last note has died away (the gap after it may be as short
            // as 20 ms). Let the note finish: frozen here, it went on as a faint steady whistle
            // until the bird sang again. Below the audible floor it is left alone, as before.
            if (bird.env >= kBirdSilent) bird.env -= birdEnvStep_ * bird.env;
            if (uniform() < (0.05f + 0.4f * motion) * blockSeconds) {
                bird.active = true;
                bird.baseHz = gull ? 1300.0f + 700.0f * uniform() : 2400.0f + 3400.0f * uniform();
                bird.hz = bird.targetHz = bird.baseHz;
                bird.notesLeft = (gull ? 2 : 3) + static_cast<int32_t>(6.0f * uniform());
                bird.blocksLeft = 0;
                bird.envTarget = 0.0f;
                const float pan = rng_.bipolar();
                const float gain = 0.05f + 0.1f * uniform();
                bird.left = gain * panLeft(pan);
                bird.right = gain * panRight(pan);
            }
            continue;
        }
        if (--bird.blocksLeft <= 0) {
            const auto blocksPerSecond = 1.0f / blockSeconds;
            if (bird.envTarget > 0.0f) {  // a short gap between notes
                bird.envTarget = 0.0f;
                bird.blocksLeft = static_cast<int32_t>((0.02f + 0.08f * uniform()) * blocksPerSecond);
            } else if (--bird.notesLeft <= 0) {
                bird.active = false;
            } else {
                // A gull's cry starts high and falls. A songbird's notes wander.
                bird.hz = gull ? bird.baseHz : bird.hz;
                bird.targetHz = std::min(bird.baseHz * (gull ? 0.55f + 0.1f * uniform() : 0.75f + 0.9f * uniform()),
                                         0.4f * rate);
                bird.envTarget = 1.0f;
                const float seconds = gull ? 0.14f + 0.2f * uniform() : 0.05f + 0.13f * uniform();
                bird.blocksLeft = static_cast<int32_t>(seconds * blocksPerSecond);
            }
        }
        bird.hz += (gull ? gullGlide_ : songGlide_) * (bird.targetHz - bird.hz);
        bird.env += birdEnvStep_ * (bird.envTarget - bird.env);
    }
}

float AmbienceScene::tickBirds(float& right, float rate, BirdKind kind) noexcept {
    float left = 0.0f;
    for (Bird& bird : birds_) {
        if (bird.env < kBirdSilent) continue;
        bird.phase += bird.hz / rate;
        if (bird.phase >= 1.0f) bird.phase -= 1.0f;
        float x = fastSine(bird.phase);
        if (kind == BirdKind::Gull) {  // a harsh voice, not a whistle
            const float twice = 2.0f * bird.phase;
            x += 0.5f * fastSine(twice - std::floor(twice));
        }
        x *= bird.env;
        left += x * bird.left;
        right += x * bird.right;
    }
    return left;
}

float AmbienceScene::tickCallers(std::array<Cricket, 5>& callers, const CallShape& shape, float& right) noexcept {
    float left = 0.0f;
    for (Cricket& cricket : callers) {
        cricket.phase += cricket.increment;
        if (cricket.phase >= 1.0f) cricket.phase -= 1.0f;
        cricket.chirp += cricket.chirpIncrement;
        if (cricket.chirp >= 1.0f) cricket.chirp -= 1.0f;
        if (cricket.chirp >= shape.pulseFraction * shape.pulses) continue;
        // Half a sine per pulse, so each pulse of the chirp swells and stops.
        const float within = cricket.chirp / shape.pulseFraction;
        const float envelope = fastSine(0.5f * (within - std::floor(within)));
        float tone = fastSine(cricket.phase);
        if (shape.harmonics) {
            const float twice = 2.0f * cricket.phase;
            tone += 0.6f * fastSine(twice - std::floor(twice));
        }
        const float x = envelope * envelope * tone;
        left += x * cricket.left;
        right += x * cricket.right;
    }
    return left;
}

void AmbienceScene::updateCars(float motion, float blockSeconds, float& gainLeft, float& gainRight) noexcept {
    gainLeft = gainRight = 0.0f;
    for (Car& car : cars_) {
        if (!car.active) {
            if (uniform() < (0.03f + 0.3f * motion) * blockSeconds) {
                car.active = true;
                car.speed = (0.2f + 0.3f * uniform()) * (uniform() < 0.5f ? 1.0f : -1.0f);
                car.position = car.speed > 0.0f ? -1.1f : 1.1f;
                car.level = 0.3f + 0.7f * uniform();
            }
            continue;
        }
        car.position += car.speed * blockSeconds;
        if (std::abs(car.position) > 1.1f) {
            car.active = false;
            continue;
        }
        const float near = std::max(0.0f, 1.0f - car.position * car.position);
        const float gain = car.level * near * near;
        const float pan = std::clamp(car.position, -1.0f, 1.0f);
        gainLeft += gain * panLeft(pan);
        gainRight += gain * panRight(pan);
    }
}

void AmbienceScene::updateTalkers(float rate) noexcept {
    for (Talker& talker : talkers_) {
        if (--talker.blocksLeft <= 0) {
            // A new syllable: new vowel formants, or a pause for breath.
            const int32_t tuned = kSyllableBlocks + static_cast<int32_t>(static_cast<float>(kSyllableSpread) * uniform());
            talker.blocksLeft = static_cast<int32_t>(static_cast<float>(tuned) * blocksPerTuned_ + 0.5f);
            talker.envTarget = uniform() < 0.25f ? 0.0f : 0.4f + 0.6f * uniform();
            talker.low.tune(300.0f + 500.0f * uniform(), rate, 0.25f);
            talker.high.tune(900.0f + 1300.0f * uniform(), rate, 0.3f);
            const float pan = rng_.bipolar();
            talker.left = panLeft(pan);
            talker.right = panRight(pan);
        }
        talker.env += talkerEnvStep_ * (talker.envTarget - talker.env);
    }
}

float AmbienceScene::tickTalkers(float excitation, float& right) noexcept {
    float left = 0.0f;
    for (Talker& talker : talkers_) {
        const float x = talker.env * (talker.low.process(excitation) + 0.6f * talker.high.process(excitation));
        left += x * talker.left;
        right += x * talker.right;
    }
    return left;
}

void AmbienceScene::process(float* left, float* right, int32_t frames, int32_t scene, float level, float tone,
                            float motion, float detail, float keySemitones) noexcept {
    selectScene(scene, level);
    if (scene_ == kOff || gain_ <= 0.0f) return;

    const auto rate = static_cast<float>(fs_);
    const float blockSeconds = static_cast<float>(frames) / rate;
    motion = std::clamp(motion, 0.0f, 1.0f);
    const float cutoff = 9000.0f * std::pow(3.0f, tone) * (scene_ == kUnderwater ? kUnderwaterCutoff : 1.0f);
    toneL_.setCutoff(cutoff, fs_);
    toneR_.setCutoff(cutoff, fs_);

    const float output = kOutputGain * gain_;
    float lowGain = 0.0f, midGain = 0.0f, bandGain = 0.0f;
    float carLeft = 0.0f, carRight = 0.0f;
    float whistleHz = 0.0f, whistleGain = 0.0f;

    switch (scene_) {
        case kRain:
            midGain = 0.5f;
            lowGain = 0.15f;
            rain(15.0f + 280.0f * motion * motion, blockSeconds);
            break;
        case kWind: {
            const float gust = walk(0.01f + 0.05f * motion, 0.3f + 0.7f * motion);
            const float hzA = 180.0f + 900.0f * gust;
            const float hzB = 420.0f + 1500.0f * gust * gust;
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(hzA, rate, 0.5f);
                bandB_[c].tune(hzB, rate, 0.35f);
            }
            bandGain = 0.5f + 1.4f * gust;
            break;
        }
        case kOcean: {
            const float wash = swell(motion, blockSeconds);
            lowGain = 0.25f + 0.55f * wash;
            midGain = 0.06f + 0.75f * wash * wash;
            break;
        }
        case kRoom:
            lowGain = 0.5f;
            midGain = 0.02f;
            break;
        case kVinyl: {
            midGain = 0.05f;
            lowGain = 0.12f;
            if (uniform() < (1.5f + 28.0f * motion * motion) * blockSeconds) {
                const float gain = 0.08f + 0.6f * static_cast<float>(std::pow(rng_.uniform(), 6.0));
                startDrop(2500.0f + 5000.0f * uniform(), 0.0003f, gain, rng_.bipolar() * 0.4f);
            }
            break;
        }
        case kStorm: {
            midGain = 0.75f;
            rain(180.0f + 300.0f * motion, blockSeconds);
            rollThunder(0.02f + 0.12f * motion, 0.8f, blockSeconds);
            lowGain = 0.2f + 2.6f * thunder_ * (0.55f + 0.45f * walk(0.2f, 1.0f));  // a fluttering rumble
            break;
        }
        case kStream: {
            midGain = 0.16f;
            lowGain = 0.1f;
            bubbles(40.0f + 200.0f * motion, 450.0f, 1800.0f, 0.08f, blockSeconds);
            break;
        }
        case kFire: {
            const float flicker = walk(0.05f, 1.0f);
            lowGain = 0.3f + 0.45f * flicker;
            midGain = 0.03f + 0.12f * flicker * flicker;
            if (uniform() < (5.0f + 50.0f * motion * motion) * blockSeconds) {
                const float size = static_cast<float>(std::pow(rng_.uniform(), 3.0));
                const float hz = 1400.0f + 6500.0f * uniform() * (1.0f - 0.6f * size);
                startDrop(hz, 0.0006f + 0.0035f * size, 0.08f + 0.7f * size, rng_.bipolar() * 0.7f);
            }
            break;
        }
        case kForest: {
            const float rustle = walk(0.02f + 0.06f * motion, 1.0f);
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(1800.0f + 2500.0f * rustle, rate, 1.2f);
                bandB_[c].tune(380.0f, rate, 0.7f);
            }
            bandGain = 0.08f + 0.5f * rustle * rustle;
            lowGain = 0.04f;
            updateBirds(motion, blockSeconds, rate, BirdKind::Song, kFewBirds);
            break;
        }
        case kNight:
            midGain = 0.05f;
            lowGain = 0.12f;
            break;
        case kCave:
            lowGain = 0.22f;
            midGain = 0.015f;
            if (uniform() < (0.3f + 2.4f * motion) * blockSeconds) {
                startDrop(1000.0f + 2200.0f * uniform(), 0.025f + 0.03f * uniform(), 0.25f + 0.35f * uniform(),
                          rng_.bipolar() * 0.8f, 1.01f);
            }
            updateDrops();
            break;
        case kCity: {
            lowGain = 0.5f;
            midGain = 0.05f;
            for (size_t c = 0; c < 2; ++c) bandA_[c].tune(420.0f, rate, 0.8f);
            updateCars(motion, blockSeconds, carLeft, carRight);
            break;
        }
        case kCafe:
            midGain = 0.04f;
            lowGain = 0.06f;
            updateTalkers(rate);
            if (uniform() < (0.2f + 1.6f * motion) * blockSeconds) {
                startDrop(3000.0f + 4000.0f * uniform(), 0.012f + 0.03f * uniform(), 0.05f + 0.1f * uniform(),
                          rng_.bipolar() * 0.8f);
            }
            break;
        case kRoofRain:
            midGain = 0.3f;
            lowGain = 0.14f;
            rain(8.0f + 160.0f * motion * motion, blockSeconds);
            if (uniform() < (6.0f + 60.0f * motion * motion) * blockSeconds) {
                startDrop(170.0f + 520.0f * uniform() * uniform(), 0.008f + 0.02f * uniform(), 0.1f + 0.22f * uniform(),
                          rng_.bipolar());
            }
            break;
        case kWaterfall: {
            const float surge = walk(0.02f, 0.4f);
            midGain = 0.8f + 0.3f * surge;
            lowGain = 0.5f;
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(650.0f, rate, 1.0f);
                bandB_[c].tune(1800.0f, rate, 1.0f);
            }
            bandGain = 0.25f;
            bubbles(20.0f + 80.0f * motion, 500.0f, 1500.0f, 0.04f, blockSeconds);
            break;
        }
        case kBeach: {
            const float wash = swell(motion, blockSeconds);
            lowGain = 0.2f + 0.5f * wash;
            midGain = 0.05f + 0.7f * wash * wash;
            updateBirds(0.1f + 0.4f * motion, blockSeconds, rate, BirdKind::Gull, kFewBirds);
            break;
        }
        case kHarbour:
            lowGain = 0.3f;
            midGain = 0.03f;
            if (uniform() < (1.5f + 6.0f * motion) * blockSeconds) {  // water on the hull
                startDrop(140.0f + 420.0f * uniform(), 0.03f + 0.05f * uniform(), 0.05f + 0.1f * uniform(),
                          rng_.bipolar() * 0.8f, 1.006f);
            }
            if (uniform() < 0.3f * blockSeconds) {  // a rope taking the strain
                startDrop(420.0f + 200.0f * uniform(), 0.07f, 0.03f, rng_.bipolar(), 0.998f);
            }
            if (uniform() < (0.04f + 0.1f * motion) * blockSeconds) strikeBell(kBuoyHz, 0.04f, rng_.bipolar() * 0.6f);
            updateDrops();
            updateBirds(0.03f + 0.1f * motion, blockSeconds, rate, BirdKind::Gull, 1);
            break;
        case kSnowstorm: {
            const float gust = walk(0.015f + 0.06f * motion, 0.4f + 0.6f * motion);
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(900.0f + 2200.0f * gust, rate, 0.18f);
                bandB_[c].tune(2000.0f + 2600.0f * gust * gust, rate, 0.25f);
            }
            bandGain = 0.25f + 0.7f * gust;
            midGain = 0.12f + 0.2f * gust;
            lowGain = 0.06f;
            break;
        }
        case kFarThunder:
            midGain = 0.01f;
            rollThunder(0.03f + 0.2f * motion, 1.6f, blockSeconds);
            lowGain = 0.05f + 3.4f * thunder_ * (0.55f + 0.45f * walk(0.2f, 1.0f));
            break;
        case kJungle: {
            const float rustle = walk(0.02f + 0.06f * motion, 1.0f);
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(1400.0f + 2000.0f * rustle, rate, 1.2f);
                bandB_[c].tune(6200.0f, rate, 0.15f);  // the steady insects
            }
            bandGain = 0.05f + 0.25f * rustle * rustle;
            lowGain = 0.05f;
            updateBirds(0.5f + 0.5f * motion, blockSeconds, rate, BirdKind::Song, kBirds);
            break;
        }
        case kPond:
            midGain = 0.03f;
            lowGain = 0.1f;
            if (uniform() < (0.5f + 2.0f * motion) * blockSeconds) {
                startDrop(350.0f + 500.0f * uniform(), 0.02f, 0.04f, rng_.bipolar(), 1.01f);
            }
            updateDrops();
            break;
        case kChimes: {
            const float breeze = walk(0.02f + 0.05f * motion, 1.0f);
            midGain = 0.02f + 0.06f * breeze;
            lowGain = 0.04f;
            if (uniform() < (0.2f + 3.0f * motion) * (0.3f + breeze) * blockSeconds) {
                const auto note = static_cast<size_t>(uniform() * 5.99f);
                strikeChime(kChimeNotes[note] * std::pow(2.0f, keySemitones / 12.0f), 0.05f + 0.07f * uniform(),
                            rng_.bipolar() * 0.7f);
            }
            break;
        }
        case kTemple:
            lowGain = 0.12f;
            midGain = 0.008f;
            if (uniform() < (0.06f + 0.3f * motion) * blockSeconds) {
                const auto note = static_cast<size_t>(uniform() * 2.99f);
                strikeBell(kBellNotes[note] * std::pow(2.0f, keySemitones / 12.0f), 0.06f + 0.04f * uniform(),
                           rng_.bipolar() * 0.4f);
            }
            break;
        case kTrain: {
            lowGain = 0.55f;
            midGain = 0.1f;
            const auto carSeconds = static_cast<double>(1.2f - 0.7f * motion);
            beatClock_ += static_cast<double>(blockSeconds);
            if (beatClock_ >= carSeconds * static_cast<double>(kClackAt[static_cast<size_t>(beatStep_)])) {
                const float pan = rng_.bipolar() * 0.2f;
                startDrop(110.0f + 60.0f * uniform(), 0.06f, 0.5f, pan);
                startDrop(1800.0f + 900.0f * uniform(), 0.012f, 0.1f, pan);
                if (++beatStep_ >= static_cast<int32_t>(std::size(kClackAt))) {
                    beatStep_ = 0;
                    beatClock_ -= carSeconds;
                }
            }
            break;
        }
        case kCabin:
            lowGain = 0.55f;
            midGain = 0.16f;
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(170.0f, rate, 0.25f);
                bandB_[c].tune(340.0f, rate, 0.3f);
            }
            bandGain = 0.3f;
            break;
        case kClock: {
            lowGain = 0.08f;
            midGain = 0.006f;
            beatClock_ += static_cast<double>(blockSeconds);
            if (beatClock_ >= 1.0 / (1.0 + static_cast<double>(motion))) {
                beatClock_ = 0.0;
                beatStep_ = 1 - beatStep_;
                const float pan = beatStep_ == 0 ? -0.1f : 0.1f;
                startDrop(beatStep_ == 0 ? 3100.0f : 2300.0f, 0.003f, 0.3f, pan);
                startDrop(900.0f, 0.009f, 0.16f, pan);
            }
            break;
        }
        case kRadio: {
            const float dial = walk(0.02f + 0.05f * motion, 1.0f);
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(300.0f + 3000.0f * dial, rate, 0.12f);
                bandB_[c].tune(450.0f + 4500.0f * dial, rate, 0.2f);
            }
            bandGain = 0.3f;
            midGain = 0.12f + 0.25f * (1.0f - dial);
            whistleHz = 800.0f + 3200.0f * dial;
            whistleGain = 0.02f * dial;
            if (uniform() < (1.0f + 10.0f * motion) * blockSeconds) {
                startDrop(2500.0f + 4000.0f * uniform(), 0.0004f, 0.15f, rng_.bipolar() * 0.3f);
            }
            break;
        }
        case kUnderwater: {
            const float current = walk(0.01f, 1.0f);
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(120.0f + 140.0f * current, rate, 0.4f);
                // For so low a band the coefficient is proportional to hertz over sample rate.
                bandB_[c].f = kUnderwaterBodyF * blockRatio_;
                bandB_[c].q = kUnderwaterBodyDamping;
            }
            bandGain = 0.5f;
            lowGain = 0.5f;
            bubbles(3.0f + 30.0f * motion, 250.0f, 700.0f, 0.12f, blockSeconds);
            break;
        }
        case kSpace: {
            const float drift = walk(0.004f + 0.02f * motion, 1.0f);
            for (size_t c = 0; c < 2; ++c) {
                bandA_[c].tune(90.0f + 260.0f * drift, rate, 0.06f);
                bandB_[c].tune(1300.0f - 900.0f * drift, rate, 0.08f);
            }
            bandGain = 0.22f;
            lowGain = 0.08f;
            if (uniform() < (0.05f + 0.3f * motion) * blockSeconds) {
                startDrop(1600.0f + 4000.0f * uniform(), 1.2f + uniform(), 0.012f + 0.02f * uniform(), rng_.bipolar());
            }
            break;
        }
        case kAudience:
            lowGain = 0.1f;
            updateTalkers(rate);
            if (burst_ < 0.02f && uniform() < (0.1f + 0.6f * motion) * blockSeconds) burst_ = 0.4f + 0.4f * uniform();
            burst_ *= std::exp(-blockSeconds / 0.06f);
            midGain = 0.05f + 0.9f * burst_;
            break;
        default:
            break;
    }

    // At the middle of Detail both play in full; either side takes the other away.
    detail = std::clamp(detail, 0.0f, 1.0f);
    const float bedGain = std::min(1.0f, 2.0f * (1.0f - detail));
    const float eventGain = std::min(1.0f, 2.0f * detail);
    const auto whistleInc = static_cast<double>(kTwoPi * whistleHz / fs_);

    const auto humInc = static_cast<double>(kTwoPi * kHumHz / fs_);
    const float echoSamples = rate;
    const auto echoLeft = static_cast<size_t>(kCaveEchoLeft * echoSamples);
    const auto echoRight = static_cast<size_t>(kCaveEchoRight * echoSamples);

    for (int32_t n = 0; n < frames; ++n) {
        const float pinkL = noise(0), pinkR = noise(1);
        float l = midGain * hissL_.process(pinkL) + lowGain * brown_[0];
        float r = midGain * hissR_.process(pinkR) + lowGain * brown_[1];
        if (bandGain > 0.0f) {
            l += bandGain * (bandA_[0].process(pinkL) + 0.6f * bandB_[0].process(pinkL));
            r += bandGain * (bandA_[1].process(pinkR) + 0.6f * bandB_[1].process(pinkR));
        }
        float eventRight = 0.0f;
        float eventLeft = tickDrops(eventRight);
        switch (scene_) {
            case kRoom: {
                humPhase_ += humInc;
                if (humPhase_ > kTwoPi) humPhase_ -= kTwoPi;
                const float hum = 0.02f * static_cast<float>(std::sin(humPhase_));
                l += hum;
                r += hum;
                break;
            }
            case kForest:
                eventLeft += tickBirds(eventRight, rate, BirdKind::Song);
                break;
            case kNight:
                eventLeft += tickCallers(crickets_, kCricketCall, eventRight);
                break;
            case kBeach:
            case kHarbour:
                eventLeft += tickBirds(eventRight, rate, BirdKind::Gull);
                break;
            case kJungle:
                eventLeft += tickBirds(eventRight, rate, BirdKind::Song);
                eventLeft += tickCallers(crickets_, kCricketCall, eventRight);
                break;
            case kPond:
                eventLeft += tickCallers(frogs_, kFrogCall, eventRight);
                eventLeft += 0.4f * tickCallers(crickets_, kCricketCall, eventRight);
                break;
            case kRadio: {
                humPhase_ += whistleInc;
                if (humPhase_ > kTwoPi) humPhase_ -= kTwoPi;
                const float whistle = whistleGain * static_cast<float>(std::sin(humPhase_));
                l += whistle;
                r += whistle;
                break;
            }
            case kCity:
                l += carLeft * bandA_[0].process(pinkL);
                r += carRight * bandA_[1].process(pinkR);
                break;
            case kCafe:
                eventLeft += 2.2f * tickTalkers(0.5f * (pinkL + pinkR), eventRight);
                break;
            case kAudience:  // more people, further off
                eventLeft += 0.9f * tickTalkers(0.5f * (pinkL + pinkR), eventRight);
                break;
            default:
                break;
        }
        l = bedGain * l + eventGain * eventLeft;
        r = bedGain * r + eventGain * eventRight;
        if (scene_ == kCave) {
            const float tapL = echoL_.read(echoLeft);
            const float tapR = echoR_.read(echoRight);
            echoL_.push(0.5f * l + kCaveFeedback * tapR);
            echoR_.push(0.5f * r + kCaveFeedback * tapL);
            l += kCaveEchoLevel * tapL;
            r += kCaveEchoLevel * tapR;
        }
        left[n] += output * toneL_.process(l);
        right[n] += output * toneR_.process(r);
    }
}

}  // namespace hk

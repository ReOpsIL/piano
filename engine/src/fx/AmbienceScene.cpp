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
    kOff, kRain, kWind, kOcean, kRoom, kVinyl, kStorm, kStream, kFire, kForest, kNight, kCave, kCity, kCafe
};

constexpr float kOutputGain = 0.35f;
constexpr float kFadeRate = 0.02f;  ///< Per block: a scene change fades over about 50 ms.
constexpr double kHumHz = 50.0;
constexpr float kCaveEchoLeft = 0.23f, kCaveEchoRight = 0.31f;  ///< Seconds.
constexpr float kCaveFeedback = 0.45f, kCaveEchoLevel = 0.6f;
constexpr float kPulseFraction = 0.08f;  ///< A cricket pulse, as a fraction of its chirp period.
constexpr float kPulsesPerChirp = 3.0f;

/** Equal-power gains for pan -1..+1. */
inline float panLeft(float pan) noexcept { return std::sqrt(0.5f * (1.0f - pan)); }
inline float panRight(float pan) noexcept { return std::sqrt(0.5f * (1.0f + pan)); }

}  // namespace

void AmbienceScene::Band::tune(float hz, float rate, float damping) noexcept {
    f = 2.0f * std::sin(static_cast<float>(kPi) * hz / rate);
    q = damping;
}

void AmbienceScene::prepare(double sampleRate, uint64_t seed) {
    fs_ = sampleRate;
    rng_.reseed(seed);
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
    drop.sweep = sweep;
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
        drop.omega = std::min(drop.omega * drop.sweep, 1.5f);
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
        gain_ -= kFadeRate;
        if (gain_ <= 0.0f) {
            gain_ = 0.0f;
            scene_ = scene;
            drops_ = {};
            birds_ = {};
            cars_ = {};
            thunder_ = 0.0f;
            walk_ = walkTarget_ = 0.5f;
            echoL_.clear();
            echoR_.clear();
        }
    } else {
        const float target = scene == kOff ? 0.0f : level * level;  // level is perceptual
        gain_ += std::clamp(target - gain_, -kFadeRate, kFadeRate);
    }
}

/** Advances the slow random walk by one block; returns its position, 0..1. */
float AmbienceScene::walk(float rate, float amount) noexcept {
    if (uniform() < rate) walkTarget_ = 0.5f + amount * (uniform() - 0.5f);
    walk_ += 0.004f * (walkTarget_ - walk_);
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

void AmbienceScene::updateBirds(float motion, float blockSeconds, float rate) noexcept {
    for (Bird& bird : birds_) {
        if (!bird.active) {
            if (uniform() < (0.05f + 0.4f * motion) * blockSeconds) {
                bird.active = true;
                bird.baseHz = 2400.0f + 3400.0f * uniform();
                bird.hz = bird.targetHz = bird.baseHz;
                bird.notesLeft = 3 + static_cast<int32_t>(6.0f * uniform());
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
                bird.targetHz = std::min(bird.baseHz * (0.75f + 0.9f * uniform()), 0.4f * rate);
                bird.envTarget = 1.0f;
                bird.blocksLeft = static_cast<int32_t>((0.05f + 0.13f * uniform()) * blocksPerSecond);
            }
        }
        bird.hz += 0.2f * (bird.targetHz - bird.hz);
        bird.env += 0.3f * (bird.envTarget - bird.env);
    }
}

float AmbienceScene::tickBirds(float& right, float rate) noexcept {
    float left = 0.0f;
    for (Bird& bird : birds_) {
        if (bird.env < 1e-4f) continue;
        bird.phase += bird.hz / rate;
        if (bird.phase >= 1.0f) bird.phase -= 1.0f;
        const float x = bird.env * fastSine(bird.phase);
        left += x * bird.left;
        right += x * bird.right;
    }
    return left;
}

float AmbienceScene::tickCrickets(float& right) noexcept {
    float left = 0.0f;
    for (Cricket& cricket : crickets_) {
        cricket.phase += cricket.increment;
        if (cricket.phase >= 1.0f) cricket.phase -= 1.0f;
        cricket.chirp += cricket.chirpIncrement;
        if (cricket.chirp >= 1.0f) cricket.chirp -= 1.0f;
        if (cricket.chirp >= kPulseFraction * kPulsesPerChirp) continue;
        // Half a sine per pulse, so each pulse of the chirp swells and stops.
        const float within = cricket.chirp / kPulseFraction;
        const float envelope = fastSine(0.5f * (within - std::floor(within)));
        const float x = envelope * envelope * fastSine(cricket.phase);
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
            talker.blocksLeft = 60 + static_cast<int32_t>(120.0f * uniform());
            talker.envTarget = uniform() < 0.25f ? 0.0f : 0.4f + 0.6f * uniform();
            talker.low.tune(300.0f + 500.0f * uniform(), rate, 0.25f);
            talker.high.tune(900.0f + 1300.0f * uniform(), rate, 0.3f);
            const float pan = rng_.bipolar();
            talker.left = panLeft(pan);
            talker.right = panRight(pan);
        }
        talker.env += 0.02f * (talker.envTarget - talker.env);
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
                            float motion) noexcept {
    selectScene(scene, level);
    if (scene_ == kOff || gain_ <= 0.0f) return;

    const auto rate = static_cast<float>(fs_);
    const float blockSeconds = static_cast<float>(frames) / rate;
    motion = std::clamp(motion, 0.0f, 1.0f);
    const float cutoff = 9000.0f * std::pow(3.0f, tone);
    toneL_.setCutoff(cutoff, fs_);
    toneR_.setCutoff(cutoff, fs_);

    const float output = kOutputGain * gain_;
    float lowGain = 0.0f, midGain = 0.0f, bandGain = 0.0f;
    float carLeft = 0.0f, carRight = 0.0f;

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
            swellPhase_ += swellRate_ * blockSeconds * kTwoPi;
            if (swellPhase_ > kTwoPi) {
                swellPhase_ -= kTwoPi;
                swellRate_ = (0.06 + 0.07 * motion) * (0.7 + 0.6 * rng_.uniform());  // irregular waves
            }
            const auto rise = static_cast<float>(0.5 * (1.0 - std::cos(swellPhase_)));
            const float wash = rise * rise;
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
            if (thunder_ < 0.02f && uniform() < (0.02f + 0.12f * motion) * blockSeconds) {
                thunder_ = 0.5f + 0.5f * uniform();
                thunderDecay_ = std::exp(-blockSeconds / (0.8f + 1.6f * uniform()));
            }
            thunder_ *= thunderDecay_;
            lowGain = 0.2f + 2.6f * thunder_ * (0.55f + 0.45f * walk(0.2f, 1.0f));  // a fluttering rumble
            break;
        }
        case kStream: {
            midGain = 0.16f;
            lowGain = 0.1f;
            for (float chance = (40.0f + 200.0f * motion) * blockSeconds; chance > 0.0f; chance -= 1.0f) {
                if (uniform() < chance) {
                    const float hz = 450.0f + 1800.0f * uniform() * uniform();
                    const float sweep = 1.004f + 0.02f * uniform();
                    startDrop(hz, 0.008f + 0.02f * uniform(), 0.02f + 0.08f * uniform(), rng_.bipolar() * 0.8f, sweep);
                }
            }
            updateDrops();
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
            updateBirds(motion, blockSeconds, rate);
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
        default:
            break;
    }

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
                eventLeft += tickBirds(eventRight, rate);
                break;
            case kNight:
                eventLeft += tickCrickets(eventRight);
                break;
            case kCity:
                l += carLeft * bandA_[0].process(pinkL);
                r += carRight * bandA_[1].process(pinkR);
                break;
            case kCafe:
                eventLeft += 2.2f * tickTalkers(0.5f * (pinkL + pinkR), eventRight);
                break;
            default:
                break;
        }
        l += eventLeft;
        r += eventRight;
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

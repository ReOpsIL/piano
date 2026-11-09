/**
 * @file TestInstruments.cpp
 * @brief Each instrument by itself: what a key does when it is played again, stolen or retuned.
 *
 * These play an instrument directly, without the engine around it, so a failure points at the
 * instrument. Each one was written against a fault that had been heard.
 */
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <utility>
#include <vector>

#include "TestFramework.h"
#include "core/LiveBuffer.h"
#include "core/Parameters.h"
#include "instruments/drums/DrumKit.h"
#include "instruments/electric/EpVoice.h"
#include "instruments/guitar/GuitarInstrument.h"
#include "instruments/modal/ModalInstrument.h"
#include "instruments/organ/TonewheelOrgan.h"
#include "instruments/particles/Particles.h"

namespace {

using P = hk::ParamId;
using Settings = std::vector<std::pair<P, float>>;
constexpr double kRate = 48000.0;

/** Applies settings to a store and hands it back, so an instrument can be built from it in one line. */
hk::ParameterStore& applied(hk::ParameterStore& store, const Settings& settings) {
    for (const auto& [id, value] : settings) store.set(id, value);
    return store;
}

/** Renders whole blocks of an instrument and returns the two channels summed. */
std::vector<float> play(hk::Instrument& instrument, double seconds, double rate = kRate) {
    std::vector<float> out;
    std::array<float, hk::kBlockSize> left{}, right{};
    for (auto block = static_cast<int32_t>(seconds * rate) / hk::kBlockSize; block > 0; --block) {
        instrument.render(left.data(), right.data());
        for (size_t n = 0; n < left.size(); ++n) out.push_back(0.5f * (left[n] + right[n]));
    }
    return out;
}

double rms(const std::vector<float>& x, double from, double to, double rate = kRate) {
    const auto first = static_cast<size_t>(from * rate);
    const auto last = std::min(static_cast<size_t>(to * rate), x.size());
    double sum = 0.0;
    for (size_t i = first; i < last; ++i) sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / static_cast<double>(std::max<size_t>(1, last - first)));
}

double peak(const std::vector<float>& x, double from, double to, double rate = kRate) {
    const auto first = static_cast<size_t>(from * rate);
    const auto last = std::min(static_cast<size_t>(to * rate), x.size());
    double top = 0.0;
    for (size_t i = first; i < last; ++i) top = std::max(top, static_cast<double>(std::abs(x[i])));
    return top;
}

/** Energy at one frequency over a stretch of the signal, under a Hann window. */
double tone(const std::vector<float>& x, double from, double to, double hz, double rate = kRate) {
    const auto first = static_cast<size_t>(from * rate);
    const auto last = std::min(static_cast<size_t>(to * rate), x.size());
    std::complex<double> sum = 0.0;
    for (size_t i = first; i < last; ++i) {
        const double t = static_cast<double>(i - first) / static_cast<double>(last - first);
        const double window = 0.5 - 0.5 * std::cos(2.0 * M_PI * t);
        sum += window * x[i] * std::polar(1.0, -2.0 * M_PI * hz * static_cast<double>(i) / rate);
    }
    return std::norm(sum);
}

/** The strongest frequency between two bounds, to a quarter of a hertz. */
double strongestHz(const std::vector<float>& x, double from, double to, double lowHz, double highHz) {
    double best = lowHz, most = -1.0;
    for (double hz = lowHz; hz <= highHz; hz += 0.25) {
        const double energy = tone(x, from, to, hz);
        if (energy > most) {
            most = energy;
            best = hz;
        }
    }
    return best;
}

}  // namespace

// ---- Organ ----------------------------------------------------------------------------------------

TEST_CASE("organ: a key pressed again the moment it is released keeps every drawbar") {
    // A sequence, the looper or the band often ends a note and starts the same one at the same
    // instant. The contacts of the release are still on their way when the press arrives.
    hk::ParameterStore store;
    hk::TonewheelOrgan organ(applied(store, {{P::RotaryMix, 0.0f}, {P::VibratoMode, 0.0f}}), kRate);
    constexpr int32_t kKey = 60 - 21;
    organ.noteOn(kKey, 0.8f);
    const double first = rms(play(organ, 0.25), 0.1, 0.25);
    CHECK(first > 1e-4);
    double quietest = first, loudest = first;
    for (int32_t repeat = 0; repeat < 32; ++repeat) {
        organ.noteOff(kKey);
        organ.noteOn(kKey, 0.8f);
        const double level = rms(play(organ, 0.25), 0.1, 0.25);
        quietest = std::min(quietest, level);
        loudest = std::max(loudest, level);
    }
    CHECK(quietest > 0.9 * first);
    CHECK(loudest < 1.1 * first);
}

// ---- Mallets --------------------------------------------------------------------------------------

TEST_CASE("mallets: a soft blow on a ringing bar is as soft as the first") {
    // Glockenspiel: no damper, so the second blow lands on a bar that is still active.
    const auto second = [](float velocity) {
        hk::ParameterStore store;
        hk::ModalInstrument mallets(applied(store, {{P::ModalType, 3.0f}, {P::ModalNoise, 0.0f}}), kRate);
        constexpr int32_t kKey = 72 - 21;
        mallets.noteOn(kKey, 0.15f);
        mallets.noteOff(kKey);
        const std::vector<float> one = play(mallets, 1.0);
        mallets.noteOn(kKey, velocity);
        mallets.noteOff(kKey);
        const std::vector<float> two = play(mallets, 0.5);
        return std::pair<double, double>{peak(one, 0.0, 0.5), peak(two, 0.0, 0.5)};
    };
    const auto [softFirst, softSecond] = second(0.15f);
    CHECK(softFirst > 1e-3);
    // What is left of the first blow adds a little, in or out of phase.
    CHECK(softSecond < 1.25 * softFirst);
    CHECK(softSecond > 0.75 * softFirst);
    const auto [unused, hardSecond] = second(1.0f);
    (void)unused;
    CHECK(hardSecond > 2.0 * softSecond);
}

TEST_CASE("mallets: a chord at the voice limit takes only the voices it needs") {
    hk::ParameterStore store;
    hk::ModalInstrument mallets(applied(store, {{P::ModalType, 3.0f}, {P::Polyphony, 8.0f}}), kRate);
    for (int32_t key = 40; key < 48; ++key) mallets.noteOn(key, 0.7f);
    play(mallets, 0.05);
    CHECK(mallets.activeVoices() == 8);
    // Four notes at once, as a chord arrives: nothing is rendered between them, so the voices
    // stolen for the first are still fading when the last one lands.
    for (int32_t key = 52; key < 56; ++key) mallets.noteOn(key, 0.7f);
    play(mallets, 0.1);
    CHECK(mallets.activeVoices() == 8);
    for (int32_t key = 52; key < 56; ++key) CHECK(mallets.keyLevel(key) > 0.01f);
}

// ---- Drums ----------------------------------------------------------------------------------------

TEST_CASE("drums: a kick starts sharp and settles on its own pitch, however hard it is hit") {
    // The jazz kit's kick is tuned to 64 Hz. Ring is turned up so there is a tail to measure.
    constexpr double kKickHz = 64.0;
    const auto kick = [](float velocity) {
        hk::ParameterStore store;
        hk::DrumKit kit(applied(store, {{P::DrumKit, 1.0f}, {P::DrumRing, 2.5f}, {P::DrumHardness, 0.0f}}), kRate);
        kit.noteOn(hk::DrumKit::kKick - 21, velocity);
        return play(kit, 0.6);
    };
    const std::vector<float> hard = kick(1.0f), soft = kick(0.2f);
    const double hardHz = strongestHz(hard, 0.2, 0.55, 20.0, 160.0);
    const double softHz = strongestHz(soft, 0.2, 0.55, 20.0, 160.0);
    CHECK_NEAR(hardHz, kKickHz, 2.5);
    CHECK_NEAR(softHz, kKickHz, 2.5);
    // The head is stretched by the blow, so the note begins above its pitch.
    CHECK(strongestHz(hard, 0.0, 0.06, 20.0, 200.0) > 1.15 * kKickHz);
}

// ---- Particles ------------------------------------------------------------------------------------

TEST_CASE("particles: a live grain never reads across the write head") {
    // The live buffer holds a slow ramp, so its newest and oldest sound differ by a whole step and
    // nothing else in it jumps. A grain that reads past the write head, or wraps round the buffer
    // to it, puts that step into the output. Long grains far back, on a high, a middle and a low
    // key, from the first moment of the engine until the buffer has gone round twice.
    hk::ParameterStore store;
    hk::Particles particles(applied(store, {{P::ParticleSource, 5.0f}, {P::ParticleRegion, 5.0f},
                                            {P::ParticleSize, 800.0f}, {P::ParticleDensity, 8.0f},
                                            {P::ParticleSpread, 0.0f}, {P::ParticleShimmer, 0.0f},
                                            {P::ParticleScatter, 0.0f}, {P::ParticleBloom, 0.01f}}),
                            kRate);
    hk::LiveBuffer live(kRate);
    live.fed = true;
    particles.setLiveBuffer(&live);
    for (const int32_t midi : {36, 84, 108}) particles.noteOn(midi - 21, 0.8f);

    std::array<float, hk::kBlockSize> left{}, right{}, ramp{};
    const auto blocks = static_cast<int32_t>(2.6 * live.frames) / hk::kBlockSize;
    float last = 0.0f, step = 0.0f;
    double energy = 0.0;
    for (int32_t block = 0; block < blocks; ++block) {
        particles.render(left.data(), right.data());
        for (const float x : left) {
            step = std::max(step, std::abs(x - last));
            last = x;
            energy += static_cast<double>(x) * x;
        }
        // As the engine does: the buffer is written after the parts have rendered.
        for (size_t n = 0; n < ramp.size(); ++n) {
            ramp[n] = 1.0f + static_cast<float>(static_cast<double>(live.position + n) / static_cast<double>(live.frames));
        }
        live.write(ramp.data(), ramp.data(), hk::kBlockSize);
    }
    CHECK(energy > 1.0);  // the cloud is still there
    CHECK(step < 0.03f);
}

// ---- Guitar ---------------------------------------------------------------------------------------

TEST_CASE("guitar: open strings answer at the tuning in use") {
    // A3 on the third string wakes the open A string at its octave. At A = 415 that is 207.65 Hz,
    // not the 220 Hz of a guitar tuned to 440.
    hk::ParameterStore store;
    hk::GuitarInstrument guitar(applied(store, {{P::GuitarResonance, 1.0f}, {P::GuitarStop, 0.03f}}), kRate);
    store.set(P::TuningA4, 415.0f);
    constexpr int32_t kA3 = 57 - 21;
    guitar.noteOn(kA3, 0.9f);
    play(guitar, 0.1);
    guitar.noteOff(kA3);
    const std::vector<float> tail = play(guitar, 1.2);
    const double tuned = tone(tail, 0.4, 1.2, 415.0 * std::exp2(-1.0));
    const double concert = tone(tail, 0.4, 1.2, 220.0);
    CHECK(tuned > 0.0);
    CHECK(tuned > 100.0 * concert);
}

// ---- Electric piano -------------------------------------------------------------------------------

TEST_CASE("electric piano: the hammer stays on the tine as long at every sample rate") {
    // A soft tip on the lowest key is the longest contact there is. Rendered at two and four times
    // the rate and thinned back, it must be the same note: a shorter contact rings the bell harder.
    const auto note = [](int32_t times) {
        hk::EpVoice voice;
        voice.prepare(kRate * times);
        hk::EpStrike strike;
        strike.velocity = 0.3f;
        strike.hardness = 0.0f;
        strike.bell = 1.0f;
        voice.strike(0, strike);
        std::vector<float> all(static_cast<size_t>(0.25 * kRate) * static_cast<size_t>(times), 0.0f);
        for (size_t at = 0; at + hk::kBlockSize <= all.size(); at += hk::kBlockSize) {
            voice.render(all.data() + at, hk::kBlockSize, hk::EpPickup{}, 0.0f, 1.0f);
        }
        std::vector<float> thinned;
        for (size_t i = 0; i < all.size(); i += static_cast<size_t>(times)) thinned.push_back(all[i]);
        return thinned;
    };
    const std::vector<float> one = note(1);
    for (const int32_t times : {2, 4}) {
        const std::vector<float> other = note(times);
        double difference = 0.0, whole = 0.0;
        for (size_t i = 0; i < std::min(one.size(), other.size()); ++i) {
            difference += std::pow(static_cast<double>(one[i]) - other[i], 2.0);
            whole += static_cast<double>(one[i]) * one[i];
        }
        CHECK(whole > 0.0);
        CHECK(difference < 0.01 * whole);
    }
}

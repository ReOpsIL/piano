/**
 * @file TestDsp.cpp
 * @brief Tests for FFT, partitioned convolution, filters, the modal kernel and the effects.
 */
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

#include "TestFramework.h"
#include "dsp/Fft.h"
#include "dsp/Filters.h"
#include "dsp/PartitionedConvolver.h"
#include "dsp/Random.h"
#include "fx/Ambience.h"
#include "fx/AmbienceScene.h"
#include "fx/Binaural.h"
#include "fx/EffectsRack.h"
#include "fx/Reverb.h"
#include "voice/ModalKernel.h"

TEST_CASE("fft matches naive DFT and round-trips") {
    const size_t n = 64;
    hk::RealFft fft(n);
    hk::Random rng(7);
    std::vector<float> x(n), re(n / 2 + 1), im(n / 2 + 1), back(n);
    for (auto& v : x) v = rng.bipolar();
    fft.forward(x.data(), re.data(), im.data());
    for (size_t k = 0; k <= n / 2; ++k) {
        std::complex<double> acc = 0.0;
        for (size_t t = 0; t < n; ++t) acc += static_cast<double>(x[t]) * std::polar(1.0, -2.0 * 3.141592653589793 * k * t / n);
        CHECK_NEAR(re[k], acc.real(), 1e-3);
        CHECK_NEAR(im[k], acc.imag(), 1e-3);
    }
    fft.inverse(re.data(), im.data(), back.data());
    for (size_t t = 0; t < n; ++t) CHECK_NEAR(back[t], x[t], 1e-5);
}

TEST_CASE("partitioned convolution equals direct convolution") {
    const size_t B = 64, irLen = 300, sigLen = 640;
    hk::Random rng(11);
    std::vector<float> ir(irLen), sig(sigLen), out(sigLen);
    for (auto& v : ir) v = rng.bipolar();
    for (auto& v : sig) v = rng.bipolar();
    hk::ConvolutionKernel kernel(ir.data(), irLen, B);
    hk::PartitionedConvolver conv;
    conv.prepare(B, kernel.numPartitions());
    conv.setKernel(&kernel);
    for (size_t pos = 0; pos < sigLen; pos += B) conv.process(sig.data() + pos, out.data() + pos);
    double maxErr = 0.0;
    for (size_t n = 0; n < sigLen; ++n) {
        double ref = 0.0;
        for (size_t k = 0; k < irLen && k <= n; ++k) ref += static_cast<double>(ir[k]) * sig[n - k];
        maxErr = std::max(maxErr, std::abs(ref - out[n]));
    }
    CHECK(maxErr < 1e-3);
}

TEST_CASE("modal kernel reproduces a damped sinusoid") {
    // One mode: a = r e^{i w}; impulse via input c = 1 at n = 0.
    const double r = 0.999, w = 0.05;
    alignas(16) float zr[4] = {}, zi[4] = {};
    alignas(16) float ar[4] = {static_cast<float>(r * std::cos(w))}, ai[4] = {static_cast<float>(r * std::sin(w))};
    alignas(16) float cr[4] = {1.0f}, ci[4] = {};
    hk::ModeBankView bank{zr, zi, ar, ai, cr, ci, 4};
    float input[64] = {1.0f};
    float out[64] = {};
    hk::renderModes(bank, input, out, 64);
    for (int n = 0; n < 64; ++n) {
        // y[n] = Re(c a^n) with the input applied before the first output sample.
        const double expect = std::pow(r, n) * std::cos(w * n);
        CHECK_NEAR(out[n], expect, 1e-4);
    }
}

TEST_CASE("reverb output is finite and decays") {
    hk::Reverb rev;
    rev.prepare(48000.0);
    hk::ReverbSettings s;
    s.decaySec = 1.0f;
    rev.setSettings(s);
    std::vector<float> inL(64, 0.0f), inR(64, 0.0f), oL(64), oR(64);
    inL[0] = inR[0] = 1.0f;
    double early = 0.0, late = 0.0;
    for (int b = 0; b < 2250; ++b) {  // 3 s
        rev.process(inL.data(), inR.data(), oL.data(), oR.data(), 64);
        inL[0] = inR[0] = 0.0f;
        for (int n = 0; n < 64; ++n) {
            CHECK(std::isfinite(oL[n]) && std::isfinite(oR[n]));
            const double e = oL[n] * oL[n] + oR[n] * oR[n];
            if (b < 750) early += e; else if (b >= 1500) late += e;
        }
    }
    CHECK(early > 0.0);
    CHECK(late < early * 1e-3);
}

TEST_CASE("reverb: damping shortens the treble of the tail and leaves the body alone") {
    // The tail of an impulse at 0.6 to 1.0 s, in a band around `hz` (a spread of frequencies, so
    // no single mode of the network decides it).
    auto tail = [](float damping) {
        hk::Reverb rev;
        rev.prepare(48000.0);
        hk::ReverbSettings s;
        s.decaySec = 2.0f;
        s.damping = damping;
        rev.setSettings(s);
        std::vector<float> inL(64, 0.0f), inR(64, 0.0f), oL(64), oR(64), out;
        inL[0] = inR[0] = 1.0f;
        for (int b = 0; b < 750; ++b) {  // 1 s
            rev.process(inL.data(), inR.data(), oL.data(), oR.data(), 64);
            inL[0] = inR[0] = 0.0f;
            for (int n = 0; n < 64; ++n) out.push_back(oL[n] + oR[n]);
        }
        return out;
    };
    auto band = [](const std::vector<float>& x, double hz) {
        double energy = 0.0;
        for (int k = -6; k <= 6; ++k) {
            const double f = hz * (1.0 + 0.015 * k);
            std::complex<double> sum = 0.0;
            for (size_t i = 28800; i < 48000; ++i) sum += static_cast<double>(x[i]) * std::polar(1.0, -2.0 * M_PI * f * i / 48000.0);
            energy += std::norm(sum);
        }
        return energy;
    };
    const auto bright = tail(0.0f), middle = tail(0.5f), dark = tail(1.0f);
    // At 5 kHz the treble dies far sooner with damping; it once changed only the top octave.
    CHECK(band(dark, 5000.0) < 0.01 * band(bright, 5000.0));
    CHECK(band(middle, 5000.0) < 0.2 * band(bright, 5000.0));
    CHECK(band(dark, 5000.0) < band(middle, 5000.0));
    // The body of the room keeps its decay: within 2 dB at 250 Hz.
    const double low = band(dark, 250.0) / band(bright, 250.0);
    CHECK(low > 0.63 && low < 1.6);
}

// ---- Echo ---------------------------------------------------------------------------------------

TEST_CASE("echo: the repeats of a short note ring on after the echo is turned off") {
    const double fs = 48000.0;
    const int32_t B = 64;
    hk::EffectsRack rack;
    rack.prepare(fs);
    CHECK(rack.idle());  // a part with no effects never runs its rack

    // A 20 ms note into a 375 ms echo. A tenth of a second later the echo is turned off, as a
    // change of patch does. The rack is run as a Part runs it: skipped while idle, cleared once idle.
    hk::EffectSettings fx;
    fx.delay = 0.6f;
    fx.delayMs = 375.0f;
    fx.delayFeedback = 0.3f;
    const int32_t noteFrames = 960;
    const auto blocks = static_cast<int32_t>(8.0 * fs / B);
    std::vector<float> peaks(static_cast<size_t>(blocks), 0.0f);
    int32_t frame = 0;
    for (int32_t b = 0; b < blocks; ++b) {
        float left[B], right[B];
        for (int32_t n = 0; n < B; ++n, ++frame) {
            const float t = static_cast<float>(frame);
            const float x = frame < noteFrames
                                ? 0.5f * std::sin(6.2831853f * 440.0f * t / 48000.0f) * std::sin(3.14159265f * t / noteFrames)
                                : 0.0f;
            left[n] = right[n] = x;
        }
        if (frame > 4800) fx.delay = 0.0f;
        rack.setSettings(fx);
        if (!rack.idle()) {
            rack.processPhaser(left, right, B);
            rack.processStereo(left, right, B);
            if (rack.idle()) rack.reset();
        }
        for (int32_t n = 0; n < B; ++n) {
            peaks[static_cast<size_t>(b)] = std::max({peaks[static_cast<size_t>(b)], std::abs(left[n]), std::abs(right[n])});
        }
    }
    const auto peakBetween = [&](double from, double to) {
        float peak = 0.0f;
        for (auto b = static_cast<size_t>(from * fs / B); b < static_cast<size_t>(to * fs / B); ++b) peak = std::max(peak, peaks[b]);
        return peak;
    };
    const float first = peakBetween(0.3, 0.68), second = peakBetween(0.68, 1.05), third = peakBetween(1.05, 1.43);
    CHECK(first > 0.03f);
    // Between two repeats the echo's outputs are silent for whole blocks. That is not the end of it.
    CHECK(second > 0.2f * first);
    CHECK(third > 0.2f * second);
    // Once the repeats really have died away the rack is skipped again.
    CHECK(rack.idle());
    CHECK(peakBetween(7.5, 8.0) == 0.0f);
}

// ---- Binaural beat ------------------------------------------------------------------------------

namespace {

/** Frequency of a steady tone, from its first and last rising zero crossings. */
double toneHz(const std::vector<float>& x, double fs) {
    double first = -1.0, last = -1.0;
    int32_t crossings = 0;
    for (size_t i = 1; i < x.size(); ++i) {
        if (x[i - 1] < 0.0f && x[i] >= 0.0f) {
            const double at = static_cast<double>(i - 1) + static_cast<double>(-x[i - 1]) / static_cast<double>(x[i] - x[i - 1]);
            if (crossings == 0) first = at;
            last = at;
            ++crossings;
        }
    }
    return crossings > 1 ? (crossings - 1) * fs / (last - first) : 0.0;
}

}  // namespace

TEST_CASE("binaural beat: the tone arrives at a new key and a new beat") {
    const double fs = 48000.0;
    hk::BinauralBeat beat;
    beat.prepare(fs);
    std::vector<float> left, right;
    const auto run = [&](float carrierHz, float beatHz, double seconds, bool keep) {
        const auto blocks = static_cast<int32_t>(seconds * fs / 64);
        for (int32_t b = 0; b < blocks; ++b) {
            float l[64] = {}, r[64] = {};
            beat.process(l, r, 64, carrierHz, beatHz, 0.05f);
            if (keep) {
                left.insert(left.end(), l, l + 64);
                right.insert(right.end(), r, r + 64);
            }
        }
    };
    run(130.81f, 2.0f, 5.0, false);  // C3, where the first piece is at home
    run(196.0f, 6.0f, 50.0, false);  // the next piece is in G, with a faster beat: over 30 glide times
    run(196.0f, 6.0f, 10.0, true);
    const double leftHz = toneHz(left, fs), rightHz = toneHz(right, fs);
    CHECK_NEAR(leftHz, 196.0, 0.02);          // it used to stop half a hertz flat
    CHECK_NEAR(rightHz - leftHz, 6.0, 0.005);
}

// ---- Ambience -----------------------------------------------------------------------------------

namespace {

constexpr int32_t kRain = 1, kForest = 9, kJungle = 20, kUnderwater = 28;

/** Milliseconds a scene takes to fade out once it is turned off. */
double sceneFadeOutMs(double fs) {
    hk::AmbienceScene scene;
    scene.prepare(fs, 1);
    float left[64], right[64];
    for (int32_t b = 0; b < static_cast<int32_t>(0.5 * fs / 64); ++b) {
        scene.process(left, right, 64, kRain, 1.0f, 0.0f, 0.5f, 0.5f, 0.0f);
    }
    int32_t blocks = 0;
    while (scene.running(0) && blocks < 100000) {
        scene.process(left, right, 64, 0, 1.0f, 0.0f, 0.5f, 0.5f, 0.0f);
        ++blocks;
    }
    return blocks * 64 / fs * 1e3;
}

/** Level of a scene that follows the playing, 0.2 to 0.4 s after the playing starts, against its full level. */
double followShare(double fs) {
    hk::Ambience ambience;
    ambience.prepare(fs);
    hk::AmbienceSettings s;
    s.scene = kRain;
    s.level = 1.0f;
    s.detail = 0.0f;      // the steady bed only
    s.evolve = 0.0f;
    s.follow = 1.0f;
    s.lowCutHz = 800.0f;  // without the slow rumble, a short stretch has a steady level
    const double blocksPerSecond = fs / 64;
    double early = 0.0, late = 0.0;
    const auto run = [&](double from, double to, float playing, double* energy) {
        for (auto b = static_cast<int32_t>(from * blocksPerSecond); b < static_cast<int32_t>(to * blocksPerSecond); ++b) {
            float left[64] = {}, right[64] = {};
            ambience.process(left, right, 64, s, playing);
            if (energy != nullptr) {
                for (int32_t n = 0; n < 64; ++n) *energy += static_cast<double>(left[n]) * left[n] + static_cast<double>(right[n]) * right[n];
            }
        }
    };
    run(0.0, 1.0, 0.0f, nullptr);  // the scene comes up unheard
    run(0.0, 0.2, 1.0f, nullptr);
    run(0.2, 0.4, 1.0f, &early);
    run(0.4, 2.0, 1.0f, nullptr);
    run(2.0, 4.0, 1.0f, &late);
    return std::sqrt((early / 0.2) / (late / 2.0));
}

}  // namespace

TEST_CASE("ambience: a scene moves at the same speed at 48 and 192 kHz") {
    // The slow parts of a scene step once per block, and a block is a quarter as long at 192 kHz.
    // A scene fades in 50 blocks at 48 kHz, 67 ms.
    CHECK_NEAR(sceneFadeOutMs(48000.0), 67.0, 3.0);
    CHECK_NEAR(sceneFadeOutMs(192000.0), 67.0, 3.0);
    CHECK_NEAR(sceneFadeOutMs(44100.0), 67.0, 3.0);
    // Follow brings a scene up over 0.9 s of playing: a third of the way after 0.3 s.
    CHECK_NEAR(followShare(48000.0), 0.34, 0.07);
    CHECK_NEAR(followShare(192000.0), 0.34, 0.07);
}

TEST_CASE("ambience: a bird falls silent when its phrase ends") {
    const double fs = 48000.0;
    hk::AmbienceScene scene;
    scene.prepare(fs, 0xA3B1E7ull);
    // Detail at 1 leaves only the birds, so between two phrases the scene is silent. A bird whose
    // last note never finishes fading is a faint steady tone there instead.
    int32_t loud = 0, faintRun = 0, longestFaintRun = 0;
    for (int32_t b = 0; b < static_cast<int32_t>(120.0 * fs / 64); ++b) {
        float left[64] = {}, right[64] = {};
        scene.process(left, right, 64, kForest, 1.0f, 0.0f, 0.5f, 1.0f, 0.0f);
        float peak = 0.0f;
        for (int32_t n = 0; n < 64; ++n) peak = std::max({peak, std::abs(left[n]), std::abs(right[n])});
        if (peak > 2e-3f) ++loud;
        faintRun = peak > 1e-7f && peak < 5e-4f ? faintRun + 1 : 0;
        longestFaintRun = std::max(longestFaintRun, faintRun);
    }
    CHECK(loud > 500);              // birds sang
    CHECK(longestFaintRun < 150);   // and nothing hung on for 0.2 s (a note's own fade takes 20 ms)
}

TEST_CASE("ambience: Underwater does not keep the scene before it") {
    // Energy around 6.2 kHz, where the Jungle's insects ring, in the bed of Underwater.
    const auto insectBand = [](int32_t before) {
        const double fs = 48000.0;
        hk::AmbienceScene scene;
        scene.prepare(fs, 7);
        hk::Biquad band;
        band.setBandpass(6200.0, 3.0, fs);
        float left[64], right[64];
        const auto run = [&](int32_t which, double seconds, double* energy) {
            for (int32_t b = 0; b < static_cast<int32_t>(seconds * fs / 64); ++b) {
                std::fill_n(left, 64, 0.0f);
                std::fill_n(right, 64, 0.0f);
                scene.process(left, right, 64, which, 1.0f, 0.0f, 0.5f, 0.0f, 0.0f);
                for (int32_t n = 0; n < 64; ++n) {
                    const double y = band.process(left[n]);
                    if (energy != nullptr) *energy += y * y;
                }
            }
        };
        if (before != 0) run(before, 2.0, nullptr);
        double energy = 0.0;
        run(kUnderwater, 1.0, nullptr);  // the change of scene, and its fade
        run(kUnderwater, 8.0, &energy);
        return energy;
    };
    const double alone = insectBand(0), afterJungle = insectBand(kJungle);
    CHECK(alone > 0.0);
    CHECK(afterJungle < 1.3 * alone);
    CHECK(afterJungle > 0.7 * alone);
}

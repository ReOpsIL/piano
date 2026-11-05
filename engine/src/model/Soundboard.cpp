/**
 * @file Soundboard.cpp
 * @brief Modal synthesis of the soundboard impulse responses.
 */
#include "model/Soundboard.h"

#include <algorithm>
#include <cmath>
#include <complex>

#include "dsp/Filters.h"
#include "dsp/MathUtil.h"
#include "dsp/Random.h"

namespace hk {
namespace {

constexpr double kLowestModeHz = 38.0;
constexpr double kMeanModeSpacingHz = 16.0;      ///< ~0.06 modes/Hz, typical of a grand soundboard.
constexpr double kRadiationCornerHz = 45.0;      ///< Below this the board radiates poorly (2nd order).
constexpr double kHighRolloffHz = 5500.0;
constexpr double kDampingCornerHz = 350.0;
constexpr double kMaxLengthSec = 0.85;
constexpr double kChannelCorrelation = 0.35;
constexpr double kModeCutoff = 1e-5;             ///< Stop synthesising a mode below this envelope.
/**
 * Energy of the direct (non-reverberant) radiation relative to the modal part. The board's
 * earliest response is a smooth, spectrally shaped impulse before its modes build up; without
 * it the purely modal response has Rayleigh-distributed +-10 dB peaks and dips that make
 * sparse treble notes change timbre randomly from key to key.
 */
constexpr double kDirectEnergyRatio = 1.0;
/**
 * Build-up of the board's radiation (raised-cosine onset of the impulse response). A real board
 * does not radiate at full strength the instant the bridge is pushed: its modes take a few
 * milliseconds to respond. Without it every note started with a click-like edge (C2 rose in
 * 7.8 ms vs. 15-17 ms for Pianoteq's Model D and 36-54 ms in the recordings).
 */
constexpr double kOnsetSec = 0.006;

/** Impulse response of the smooth radiation filter (same shaping as the modal amplitudes). */
std::vector<double> directRadiation(double fs, double lowCorner, double highCorner, double brightness,
                                    size_t length) {
    Biquad hp1, lp1, lp2, tilt;  // 2nd-order high-pass, 4th-order Butterworth low-pass
    hp1.setHighpass(lowCorner, 0.707, fs);
    lp1.setLowpass(highCorner, 0.54, fs);
    lp2.setLowpass(highCorner, 1.31, fs);
    tilt.setHighShelf(1000.0, 6.0 * brightness, fs);
    std::vector<double> h(length, 0.0);
    for (size_t n = 0; n < length; ++n) {
        float x = n == 0 ? 1.0f : 0.0f;
        x = tilt.process(lp2.process(lp1.process(hp1.process(x))));
        h[n] = x;
    }
    return h;
}

/** Low-frequency T60 (seconds) for a resonance setting. */
double lowT60(double resonance) noexcept { return 0.15 + 0.6 * std::clamp(resonance, 0.0, 1.0); }

}  // namespace

size_t maxSoundboardLength(double sampleRate) noexcept {
    return static_cast<size_t>(kMaxLengthSec * sampleRate) + 1;
}

void synthesizeSoundboardIr(const SoundboardParams& params, double fs, std::vector<float>& left,
                            std::vector<float>& right) {
    // Smaller boards: fewer, higher modes, weaker low-frequency radiation, shorter ring.
    const double size = std::clamp(params.sizeM / 2.74, 0.3, 1.2);
    const double tLow = lowT60(params.resonance) * std::pow(size, 0.3);
    const double spacing = kMeanModeSpacingHz / size;
    const double lowest = kLowestModeHz / std::sqrt(size);
    const double radiationCorner = kRadiationCornerHz * std::pow(size, -0.6);
    const auto length = static_cast<size_t>(std::min(kMaxLengthSec, tLow * 1.1) * fs);
    std::vector<double> accL(length, 0.0), accR(length, 0.0);

    Random rng(0x50B0A2Dull);
    const double fTop = std::min(0.45 * fs, 16000.0);
    const double highCorner = kHighRolloffHz * std::exp2(0.8 * params.brightness);
    const double tiltExponent = 0.35 * params.brightness;

    for (double f = lowest; f < fTop; f += spacing * (0.35 + 1.3 * rng.uniform())) {
        const double t60 = tLow / (1.0 + std::pow(f / kDampingCornerHz, 0.8));
        const double sigma = kLn1000 / t60;

        const double x = f / radiationCorner;
        // Second-order high-pass: a finite, unbaffled board short-circuits its lowest modes
        // acoustically (front and back radiate in antiphase), so A0-B0 fundamentals are weak,
        // but the 40-100 Hz foundation of the bass must remain (fitted with band_balance.py).
        const double x2 = x * x;
        const double radiation = x2 / (1.0 + x2);
        const double tilt = std::pow(f / 1000.0, tiltExponent);
        const double rolloff = 1.0 / std::sqrt(1.0 + std::pow(f / highCorner, 4.0));
        const double shape = radiation * tilt * rolloff * std::sqrt(sigma);

        const double g1 = rng.gaussian();
        const double g2 = rng.gaussian();
        const double ampL = shape * g1;
        const double ampR = shape * (kChannelCorrelation * g1 + std::sqrt(1.0 - kChannelCorrelation * kChannelCorrelation) * g2);

        // Damped cosine by complex rotation: z *= a each sample, output Re(z).
        const std::complex<double> a = std::exp(std::complex<double>(-sigma, kTwoPi * f) / fs);
        std::complex<double> z = 1.0;
        const double decayPerSample = std::abs(a);
        double envelope = 1.0;
        for (size_t n = 0; n < length; ++n) {
            const double re = z.real();
            accL[n] += ampL * re;
            accR[n] += ampR * re;
            z *= a;
            envelope *= decayPerSample;
            if (envelope < kModeCutoff) break;
        }
    }

    // Direct radiation path, scaled relative to the modal energy (see kDirectEnergyRatio).
    {
        const std::vector<double> direct = directRadiation(fs, radiationCorner, highCorner, params.brightness,
                                                           std::min(length, static_cast<size_t>(0.02 * fs)));
        double modal = 0.0, directEnergy = 0.0;
        for (size_t n = 0; n < length; ++n) modal += 0.5 * (accL[n] * accL[n] + accR[n] * accR[n]);
        for (double v : direct) directEnergy += v * v;
        const double g = directEnergy > 0.0 ? std::sqrt(kDirectEnergyRatio * modal / directEnergy) : 0.0;
        for (size_t n = 0; n < direct.size(); ++n) {
            accL[n] += g * direct[n];
            accR[n] += g * direct[n];
        }
    }

    // Onset build-up (see kOnsetSec).
    {
        const auto onset = std::min(length, static_cast<size_t>(kOnsetSec * fs));
        for (size_t i = 0; i < onset; ++i) {
            const double w = 0.5 * (1.0 - std::cos(kPi * static_cast<double>(i) / static_cast<double>(onset)));
            accL[i] *= w;
            accR[i] *= w;
        }
    }

    // Short raised-cosine fade at the end to avoid a truncation click.
    const size_t fade = std::min(length, static_cast<size_t>(0.03 * fs));
    for (size_t i = 0; i < fade; ++i) {
        const double w = 0.5 * (1.0 + std::cos(kPi * static_cast<double>(i + 1) / static_cast<double>(fade)));
        accL[length - fade + i] *= w;
        accR[length - fade + i] *= w;
    }

    // Normalise to unit energy (averaged over channels) so the body level is stable across settings.
    double energy = 0.0;
    for (size_t n = 0; n < length; ++n) energy += 0.5 * (accL[n] * accL[n] + accR[n] * accR[n]);
    const double norm = energy > 0.0 ? 1.0 / std::sqrt(energy) : 0.0;
    left.resize(length);
    right.resize(length);
    for (size_t n = 0; n < length; ++n) {
        left[n] = static_cast<float>(accL[n] * norm);
        right[n] = static_cast<float>(accR[n] * norm);
    }
}

std::unique_ptr<SoundboardResponse> buildSoundboard(const SoundboardParams& params, double sampleRate,
                                                    size_t blockSize) {
    std::vector<float> left, right;
    synthesizeSoundboardIr(params, sampleRate, left, right);
    auto response = std::make_unique<SoundboardResponse>();
    response->lengthSamples = left.size();
    response->left = std::make_unique<ConvolutionKernel>(left.data(), left.size(), blockSize);
    response->right = std::make_unique<ConvolutionKernel>(right.data(), right.size(), blockSize);
    return response;
}

}  // namespace hk

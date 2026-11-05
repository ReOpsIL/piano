/**
 * @file Soundboard.cpp
 * @brief Modal synthesis of the soundboard impulse responses.
 */
#include "model/Soundboard.h"

#include <algorithm>
#include <cmath>
#include <complex>

#include "dsp/MathUtil.h"
#include "dsp/Random.h"

namespace hk {
namespace {

constexpr double kLowestModeHz = 38.0;
constexpr double kMeanModeSpacingHz = 16.0;      ///< ~0.06 modes/Hz, typical of a grand soundboard.
constexpr double kRadiationCornerHz = 70.0;      ///< Below this the board radiates poorly.
constexpr double kHighRolloffHz = 7500.0;
constexpr double kDampingCornerHz = 350.0;
constexpr double kMaxLengthSec = 0.85;
constexpr double kChannelCorrelation = 0.35;
constexpr double kModeCutoff = 1e-5;             ///< Stop synthesising a mode below this envelope.

/** Low-frequency T60 (seconds) for a resonance setting. */
double lowT60(double resonance) noexcept { return 0.22 + 0.95 * std::clamp(resonance, 0.0, 1.0); }

}  // namespace

size_t maxSoundboardLength(double sampleRate) noexcept {
    return static_cast<size_t>(kMaxLengthSec * sampleRate) + 1;
}

void synthesizeSoundboardIr(const SoundboardParams& params, double fs, std::vector<float>& left,
                            std::vector<float>& right) {
    const double tLow = lowT60(params.resonance);
    const auto length = static_cast<size_t>(std::min(kMaxLengthSec, tLow * 1.1) * fs);
    std::vector<double> accL(length, 0.0), accR(length, 0.0);

    Random rng(0x50B0A2Dull);
    const double fTop = std::min(0.45 * fs, 16000.0);
    const double highCorner = kHighRolloffHz * std::exp2(0.8 * params.brightness);
    const double tiltExponent = 0.35 * params.brightness;

    for (double f = kLowestModeHz; f < fTop; f += kMeanModeSpacingHz * (0.35 + 1.3 * rng.uniform())) {
        const double t60 = tLow / (1.0 + std::pow(f / kDampingCornerHz, 0.8));
        const double sigma = kLn1000 / t60;

        const double x = f / kRadiationCornerHz;
        const double radiation = (x * x) / (1.0 + x * x);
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

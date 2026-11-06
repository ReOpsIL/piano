/**
 * @file Soundboard.cpp
 * @brief Modal synthesis of the soundboard impulse responses.
 */
#include "model/Soundboard.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>

#include "dsp/Filters.h"
#include "dsp/MathUtil.h"
#include "dsp/Random.h"

namespace hk {
namespace {

constexpr double kLowestModeHz = 38.0;
constexpr double kMeanModeSpacingHz = 16.0;      ///< ~0.06 modes/Hz, typical of a grand soundboard.
constexpr double kRadiationCornerHz = 100.0;      ///< Below this the board radiates poorly (4th order).
constexpr double kHighRolloffHz = 5500.0;
constexpr double kDampingCornerHz = 350.0;
constexpr double kMaxLengthSec = 0.85;
/**
 * Correlation between the two channels of a mode. Long wavelengths reach both ears nearly in step,
 * which gives a piano its weight; short ones arrive from all over the board and are diffuse, which
 * gives it width. With one value for all frequencies and random signs, the 100-400 Hz band came out
 * in antiphase (-0.4 to -0.8 against +0.5 to +0.8 on the Model D) and cancelled itself: a hollow,
 * notched sound like a ship's horn.
 */
constexpr double kCorrelationCornerHz = 700.0;
constexpr double kLowStereoSpread = 0.5;  ///< In-phase level difference between channels, low modes.
/** Above this the direct path differs between the channels, or it would pin the highs together. */
constexpr double kDirectStereoHz = 900.0;
constexpr double kModeCutoff = 1e-5;             ///< Stop synthesising a mode below this envelope.
/**
 * Energy of the direct (non-reverberant) radiation relative to the modal part. The board's
 * earliest response is a smooth, spectrally shaped impulse before its modes build up; without
 * it the purely modal response has Rayleigh-distributed +-10 dB peaks and dips that make
 * sparse treble notes change timbre randomly from key to key.
 */
constexpr double kDirectEnergyRatio = 1.0;
/**
 * Below this the modes fade out and the smooth path carries the sound. The lowest modes are sparse
 * and narrow, so whichever partial landed on one was lifted by a random 10 dB or more, and bass
 * notes stopped matching their neighbours.
 */
constexpr double kModalFadeHz = 140.0;
/** Fullness at its extremes: lift of the low mids, centred here, about 1.2 octaves wide. */
constexpr double kFullnessDb = 6.0;
constexpr double kFullnessLevelDb = 2.5;  ///< Offsets the lift, which falls where most notes sit.
constexpr double kFullnessHz = 220.0;
constexpr double kFullnessOctaves = 1.2;
constexpr double kFullnessDensity = 0.5;  ///< Share by which the modes close up around that centre.
constexpr double kFullnessCorner = 0.7;   ///< Octaves the radiation corner moves.

/** Impulse response of the smooth radiation filter (same shaping as the modal amplitudes). */
std::vector<double> directRadiation(double fs, double lowCorner, double highCorner, double brightness,
                                    size_t length) {
    Biquad hp1, hp2, lp1, lp2, tilt;  // 4th-order Butterworth high-pass and low-pass
    hp1.setHighpass(lowCorner, 0.54, fs);
    hp2.setHighpass(lowCorner, 1.31, fs);
    lp1.setLowpass(highCorner, 0.54, fs);
    lp2.setLowpass(highCorner, 1.31, fs);
    tilt.setHighShelf(1000.0, 6.0 * brightness, fs);
    std::vector<double> h(length, 0.0);
    for (size_t n = 0; n < length; ++n) {
        float x = n == 0 ? 1.0f : 0.0f;
        x = tilt.process(lp2.process(lp1.process(hp2.process(hp1.process(x)))));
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
    const double size = std::clamp(params.sizeM / 2.74, 0.2, 1.8);
    const double thick = 2.0 * (std::clamp(params.fullness, 0.0, 1.0) - 0.5);  // -1..1
    const double tLow = lowT60(params.resonance) * std::pow(size, 0.3);
    const double spacing = kMeanModeSpacingHz / size;
    const double lowest = kLowestModeHz / std::sqrt(size);
    const double radiationCorner = kRadiationCornerHz * std::pow(size, -0.6) * std::exp2(-kFullnessCorner * thick);
    const auto length = static_cast<size_t>(std::min(kMaxLengthSec, tLow * 1.1) * fs);
    std::vector<double> accL(length, 0.0), accR(length, 0.0);

    Random rng(0x50B0A2Dull);
    const double fTop = std::min(0.45 * fs, 16000.0);
    const double highCorner = kHighRolloffHz * std::exp2(0.8 * params.brightness);
    const double tiltExponent = 0.35 * params.brightness;

    /** How far a frequency sits inside the low-mid range that Fullness works on, 0..1. */
    const auto fullnessBell = [](double hz) {
        const double octaves = std::log2(hz / kFullnessHz) / kFullnessOctaves;
        return std::exp(-0.5 * octaves * octaves);
    };

    for (double f = lowest; f < fTop;
         f += spacing * (0.35 + 1.3 * rng.uniform()) * (1.0 - kFullnessDensity * std::max(thick, 0.0) * fullnessBell(f))) {
        const double t60 = tLow / (1.0 + std::pow(f / kDampingCornerHz, 0.8));
        const double sigma = kLn1000 / t60;

        const double x = f / radiationCorner;
        // Fourth-order high-pass: a finite, unbaffled board short-circuits its lowest modes
        // acoustically (front and back radiate in antiphase). Fitted with partial_balance.py: the
        // references lose their partials below about 80 Hz, by 25 dB at A0.
        const double x4 = x * x * x * x;
        const double radiation = x4 / std::sqrt(1.0 + x4 * x4);
        const double tilt = std::pow(f / 1000.0, tiltExponent);
        const double rolloff = 1.0 / std::sqrt(1.0 + std::pow(f / highCorner, 4.0));
        const double modalShare = f * f / (f * f + kModalFadeHz * kModalFadeHz);
        const double lift = dbToGain(kFullnessDb * thick * fullnessBell(f));
        const double shape = modalShare * radiation * tilt * rolloff * lift * std::sqrt(sigma);

        const double g1 = rng.gaussian();
        const double g2 = rng.gaussian();
        // In the low range the channels share a sign and differ only in level: a sign that differed
        // would cancel at the listener, however few modes it hit, because a low note is often one
        // partial landing beside one mode. Higher up they become independent.
        const double ratio = f / kCorrelationCornerHz;
        const double together = 1.0 / (1.0 + ratio * ratio * ratio * ratio);
        const double apart = std::sqrt(1.0 - together * together);
        const double level = kLowStereoSpread * std::clamp(g2, -1.0, 1.0);
        const double ampL = shape * (together * g1 * (1.0 - level) + apart * g1);
        const double ampR = shape * (together * g1 * (1.0 + level) + apart * g2);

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
        // The right channel's highs pass through all-pass stages: the same spectrum, a different
        // phase, so the highs stay diffuse and the lows stay together.
        Biquad split;
        split.setHighpass(kDirectStereoHz, 0.707, fs);
        std::array<double, 6> state{};
        constexpr std::array<double, 6> kAllpassHz = {1200.0, 1700.0, 2500.0, 3600.0, 5200.0, 7500.0};
        for (size_t n = 0; n < direct.size(); ++n) {
            const double high = split.process(static_cast<float>(direct[n]));
            double shifted = high;
            for (size_t i = 0; i < state.size(); ++i) {
                const double t = std::tan(kPi * kAllpassHz[i] / fs);
                const double c = (t - 1.0) / (t + 1.0);
                const double y = c * shifted + state[i];
                state[i] = shifted - c * y;
                shifted = y;
            }
            accL[n] += g * direct[n];
            accR[n] += g * (direct[n] - high + shifted);
        }
    }

    // Onset build-up.
    {
        const auto onset = std::min(length, static_cast<size_t>(params.onsetSec * fs));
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
    const double norm = (energy > 0.0 ? 1.0 / std::sqrt(energy) : 0.0) * dbToGain(-kFullnessLevelDb * thick);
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

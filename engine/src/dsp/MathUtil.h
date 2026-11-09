/**
 * @file MathUtil.h
 * @brief Small numeric helpers shared by the whole engine.
 */
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace hk {

inline constexpr double kPi = 3.14159265358979323846;
inline constexpr double kTwoPi = 2.0 * kPi;

/** Natural log of 1000: converts a T60 time into an exponential decay rate (sigma = kLn1000 / T60). */
inline constexpr double kLn1000 = 6.907755278982137;

/** Decibels to linear amplitude. */
inline float dbToGain(float db) noexcept { return std::pow(10.0f, db * 0.05f); }

/** Linear amplitude to decibels (floored at -200 dB). */
inline float gainToDb(float g) noexcept { return 20.0f * std::log10(std::max(g, 1e-10f)); }

/** Equal-tempered frequency of a MIDI note for a given A4 reference. */
inline double midiToHz(double midi, double a4 = 440.0) noexcept {
    return a4 * std::exp2((midi - 69.0) / 12.0);
}

/** Converts cents to a frequency ratio. */
inline double centsToRatio(double cents) noexcept { return std::exp2(cents / 1200.0); }

/** Linear interpolation. */
template <typename T>
constexpr T lerp(T a, T b, T t) noexcept { return a + (b - a) * t; }

/** Hermite smoothstep on [edge0, edge1] -> [0, 1]. */
inline float smoothstep(float edge0, float edge1, float x) noexcept {
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

/**
 * Piecewise-linear interpolation through (x, y) breakpoints sorted by x.
 * Values outside the range are clamped to the end points. Used for the
 * per-key design curves (inharmonicity, lengths, hammer data ...).
 */
template <size_t N>
double interpolateTable(const double (&xs)[N], const double (&ys)[N], double x) noexcept {
    if (x <= xs[0]) return ys[0];
    for (size_t i = 1; i < N; ++i) {
        if (x <= xs[i]) {
            const double t = (x - xs[i - 1]) / (xs[i] - xs[i - 1]);
            return ys[i - 1] + (ys[i] - ys[i - 1]) * t;
        }
    }
    return ys[N - 1];
}

/** One-pole smoothing coefficient for a time constant (seconds) at a given update rate (Hz). */
inline float onePoleCoefficient(double timeConstantSec, double updateRateHz) noexcept {
    if (timeConstantSec <= 0.0) return 0.0f;
    return static_cast<float>(std::exp(-1.0 / (timeConstantSec * updateRateHz)));
}

/**
 * A smoothing step `x += step * (target - x)` that was tuned for updates of one length, converted
 * to updates `ratio` times as long. The value still covers the same share of the distance in the
 * same time: what is left after one update is (1 - step), so after `ratio` of them (1 - step)^ratio.
 * At a ratio of exactly 1 the step comes back untouched, so nothing changes where it was tuned.
 */
inline float rescaleStep(float step, float ratio) noexcept {
    return ratio == 1.0f ? step : 1.0f - std::pow(1.0f - step, ratio);
}

/** The same for a decay `x *= decay` once per update. */
inline float rescaleDecay(float decay, float ratio) noexcept {
    return ratio == 1.0f ? decay : std::pow(decay, ratio);
}

/** Sine of 2 pi t for t in 0..1: a cheap parabolic approximation refined once. */
inline float fastSine(float t) noexcept {
    const float x = t < 0.5f ? t : t - 1.0f;  // -0.5 .. 0.5
    const float y = 16.0f * x * (0.5f - (x < 0.0f ? -x : x));
    return 0.225f * (y * (y < 0.0f ? -y : y) - y) + y;
}

}  // namespace hk

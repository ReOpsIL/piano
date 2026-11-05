/**
 * @file Filters.h
 * @brief Elementary recursive filters: one-pole sections, RBJ biquads, DC blocker.
 */
#pragma once

#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {

/** One-pole low-pass y[n] = (1-a) x[n] + a y[n-1]. */
class OnePoleLowpass {
public:
    /** Sets the -3 dB cutoff in Hz. */
    void setCutoff(double hz, double sampleRate) noexcept {
        a_ = static_cast<float>(std::exp(-kTwoPi * hz / sampleRate));
    }
    void setCoefficient(float a) noexcept { a_ = a; }
    float process(float x) noexcept {
        y_ = x + a_ * (y_ - x);
        return y_;
    }
    void reset(float v = 0.0f) noexcept { y_ = v; }
    float state() const noexcept { return y_; }

private:
    float a_ = 0.0f;
    float y_ = 0.0f;
};

/** First-order DC-blocking high-pass y[n] = x[n] - x[n-1] + R y[n-1]. */
class DcBlocker {
public:
    void setCutoff(double hz, double sampleRate) noexcept {
        r_ = static_cast<float>(std::exp(-kTwoPi * hz / sampleRate));
    }
    float process(float x) noexcept {
        const float y = x - x1_ + r_ * y1_;
        x1_ = x;
        y1_ = y;
        return y;
    }
    void reset() noexcept { x1_ = y1_ = 0.0f; }

private:
    float r_ = 0.999f;
    float x1_ = 0.0f, y1_ = 0.0f;
};

/**
 * Transposed direct-form II biquad with the RBJ "Audio EQ Cookbook" designs.
 * Coefficients are computed in double precision and stored as float.
 */
class Biquad {
public:
    void setLowpass(double hz, double q, double fs) noexcept { design(Type::Lowpass, hz, q, 0.0, fs); }
    void setHighpass(double hz, double q, double fs) noexcept { design(Type::Highpass, hz, q, 0.0, fs); }
    void setBandpass(double hz, double q, double fs) noexcept { design(Type::Bandpass, hz, q, 0.0, fs); }
    void setLowShelf(double hz, double gainDb, double fs) noexcept { design(Type::LowShelf, hz, 0.7071, gainDb, fs); }
    void setHighShelf(double hz, double gainDb, double fs) noexcept { design(Type::HighShelf, hz, 0.7071, gainDb, fs); }
    void setPeak(double hz, double q, double gainDb, double fs) noexcept { design(Type::Peak, hz, q, gainDb, fs); }

    float process(float x) noexcept {
        const float y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }
    void reset() noexcept { z1_ = z2_ = 0.0f; }

private:
    enum class Type { Lowpass, Highpass, Bandpass, LowShelf, HighShelf, Peak };

    void design(Type type, double hz, double q, double gainDb, double fs) noexcept {
        hz = std::clamp(hz, 1.0, 0.49 * fs);
        const double w0 = kTwoPi * hz / fs;
        const double cw = std::cos(w0), sw = std::sin(w0);
        const double alpha = sw / (2.0 * q);
        const double A = std::pow(10.0, gainDb / 40.0);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;
        switch (type) {
            case Type::Lowpass:
                b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;
            case Type::Highpass:
                b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;
            case Type::Bandpass:
                b0 = alpha; b1 = 0; b2 = -alpha;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;
            case Type::Peak:
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
                a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
                break;
            case Type::LowShelf: {
                const double s = 2 * std::sqrt(A) * alpha;
                b0 = A * ((A + 1) - (A - 1) * cw + s);
                b1 = 2 * A * ((A - 1) - (A + 1) * cw);
                b2 = A * ((A + 1) - (A - 1) * cw - s);
                a0 = (A + 1) + (A - 1) * cw + s;
                a1 = -2 * ((A - 1) + (A + 1) * cw);
                a2 = (A + 1) + (A - 1) * cw - s;
                break;
            }
            case Type::HighShelf: {
                const double s = 2 * std::sqrt(A) * alpha;
                b0 = A * ((A + 1) + (A - 1) * cw + s);
                b1 = -2 * A * ((A - 1) + (A + 1) * cw);
                b2 = A * ((A + 1) + (A - 1) * cw - s);
                a0 = (A + 1) - (A - 1) * cw + s;
                a1 = 2 * ((A - 1) - (A + 1) * cw);
                a2 = (A + 1) - (A - 1) * cw - s;
                break;
            }
        }
        b0_ = static_cast<float>(b0 / a0);
        b1_ = static_cast<float>(b1 / a0);
        b2_ = static_cast<float>(b2 / a0);
        a1_ = static_cast<float>(a1 / a0);
        a2_ = static_cast<float>(a2 / a0);
    }

    float b0_ = 1, b1_ = 0, b2_ = 0, a1_ = 0, a2_ = 0;
    float z1_ = 0, z2_ = 0;
};

/** Exponential parameter smoother (one-pole towards a target) for click-free live parameters. */
class SmoothedValue {
public:
    /** @param timeSec Time constant; @param rate Update rate in Hz (samples or blocks per second). */
    void setTime(double timeSec, double rate) noexcept { coeff_ = onePoleCoefficient(timeSec, rate); }
    void setTarget(float t) noexcept { target_ = t; }
    void snap(float v) noexcept { value_ = target_ = v; }
    float next() noexcept {
        value_ = target_ + coeff_ * (value_ - target_);
        return value_;
    }
    float value() const noexcept { return value_; }
    float target() const noexcept { return target_; }

private:
    float coeff_ = 0.0f;
    float value_ = 0.0f;
    float target_ = 0.0f;
};

}  // namespace hk

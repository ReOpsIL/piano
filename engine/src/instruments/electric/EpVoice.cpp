/**
 * @file EpVoice.cpp
 * @brief Tine / reed key model with non-linear pickups (see header).
 */
#include "instruments/electric/EpVoice.h"

#include <algorithm>
#include <cmath>
#include <complex>

#include "dsp/MathUtil.h"
#include "dsp/Random.h"
#include "dsp/PitchBend.h"

namespace hk {
namespace {

using cplx = std::complex<double>;

// Fundamental decay times (T60, seconds) by MIDI note: tines sustain far longer than reeds.
constexpr double kDecayMidi[] = {21, 40, 60, 72, 84, 96, 108};
constexpr double kTineT60[] = {14.0, 10.0, 6.5, 4.5, 2.8, 1.6, 1.0};
constexpr double kReedT60[] = {6.0, 4.6, 3.0, 2.2, 1.4, 0.8, 0.5};

// Hammer contact duration (ms) by MIDI note at medium tip hardness.
constexpr double kContactMidi[] = {21, 60, 108};
constexpr double kContactMs[] = {4.0, 1.8, 0.5};

/**
 * The longest a hammer stays on the tine. The pulse used to be capped at 256 samples whatever the
 * rate, which is this long at 48 kHz but half of it at 96 kHz, where the bottom two octaves were
 * therefore struck shorter, and brighter. It stays a cap, in time, so 48 kHz sounds as it did.
 */
constexpr double kLongestContactSeconds = 256.0 / 48000.0;

constexpr double kDamperRate = 18.0;      ///< 1/s at damper strength 1 (T60 ~ 0.4 s).
constexpr float kKillRate = 300.0f;       ///< 1/s fade for stolen voices.
constexpr float kSilence = 1e-9f;

}  // namespace

void EpVoice::strike(int32_t key, const EpStrike& s) noexcept {
    const double midi = 21.0 + key;
    const double f0 = midiToHz(midi, s.a4Hz) * centsToRatio(s.tuneCents) * static_cast<double>(s.bendRatio);
    Random rng(hashSeed(static_cast<uint64_t>(key), 0xE1EC));

    const bool fresh = !active_ || killing_ || type_ != s.type;
    type_ = s.type;
    invOmega0_ = static_cast<float>(1.0 / (kTwoPi * f0));

    // Mode set: frequency ratio, T60 and participation weight (displacement units).
    const double t60 = interpolateTable(kDecayMidi, s.type == 0 ? kTineT60 : kReedT60, midi) * s.decay;
    const double overtoneT60 = std::clamp(0.6 * std::pow(220.0 / f0, 0.3), 0.08, 1.2);
    struct Mode { double ratio, t60, weight; };
    std::array<Mode, kModes> modes{};
    if (s.type == 0) {
        modes[0] = {1.0, t60, 1.0};
        modes[1] = {1.0 + 0.0012 + 0.0008 * rng.uniform(), 1.4 * t60, 0.6 * s.tonebar};
        modes[2] = {6.27 * (1.0 + 0.05 * rng.bipolar()), overtoneT60, 0.3 * s.bell};
        modes[3] = {17.55 * (1.0 + 0.05 * rng.bipolar()), 0.3 * overtoneT60, 0.08 * s.bell};
    } else {
        modes[0] = {1.0, t60, 1.0};
        modes[1] = {1.0, t60, 0.0};
        modes[2] = {6.27 * (1.0 + 0.03 * rng.bipolar()), 0.6 * overtoneT60, 0.2 * s.bell};
        modes[3] = {17.55, 0.1, 0.0};
    }

    // Velocity -> displacement amplitude in pickup units (ff drives the pickup non-linearity).
    const double v = std::pow(std::clamp(static_cast<double>(s.velocity), 0.0, 1.0), std::max(0.1f, s.velocityCurve));
    const double amplitude = 0.06 + 0.94 * v;

    // Hammer pulse: unit-area half-sine. Harder tips and harder blows are shorter: brighter.
    const double contact = interpolateTable(kContactMidi, kContactMs, midi) * 1e-3 *
                           (1.6 - 1.1 * s.hardness) * (1.15 - 0.3 * v);
    // A pulse still playing is never longer than this either, so the two always fit the buffer.
    const int32_t longest = std::min(kPulseCapacity, static_cast<int32_t>(kLongestContactSeconds * fs_ + 0.5));
    const auto len = std::clamp(static_cast<int32_t>(contact * fs_), 1, longest);
    std::array<double, kPulseCapacity> shape{};
    double area = 0.0;
    for (int32_t i = 0; i < len; ++i) {
        shape[static_cast<size_t>(i)] = std::sin(kPi * (i + 0.5) / len);
        area += shape[static_cast<size_t>(i)] / fs_;
    }

    for (int32_t k = 0; k < kModes; ++k) {
        const Mode& m = modes[static_cast<size_t>(k)];
        const double f = f0 * m.ratio;
        const bool audible = m.weight > 0.0 && f < 0.45 * fs_;
        const cplx lambda(-kLn1000 / std::max(0.01, m.t60), kTwoPi * f);
        const cplx a = std::exp(lambda / fs_);
        // Impulse -> displacement starts as a sine: W = -i * amplitude * weight; ZOH input.
        const cplx c = audible ? cplx(0.0, -amplitude * m.weight) * (a - 1.0) / lambda : cplx(0.0);
        const auto i = static_cast<size_t>(k);
        if (fresh) {
            zr_[i] = zi_[i] = 0.0f;
            ar_[i] = static_cast<float>(a.real());
            ai_[i] = static_cast<float>(a.imag());
            lr_[i] = static_cast<float>(lambda.real());
            li_[i] = static_cast<float>(lambda.imag());
        }
        cr_[i] = static_cast<float>(c.real());
        ci_[i] = static_cast<float>(c.imag());
        // Dampers are less effective on the long bass tines and kill overtones faster.
        const double dampScale = (k >= 2 ? 2.0 : 1.0) * (0.6 + 0.4 * std::min(1.0, f0 / 200.0));
        damp_[i] = static_cast<float>(kDamperRate * dampScale / fs_);
    }

    // Queue the pulse (adds onto any pulse still playing).
    const int32_t remaining = pulseLen_ - pulsePos_;
    for (int32_t n = 0; n < remaining; ++n) pulse_[static_cast<size_t>(n)] = pulse_[static_cast<size_t>(pulsePos_ + n)];
    pulsePos_ = 0;
    pulseLen_ = std::max(remaining, len);
    for (int32_t n = remaining; n < pulseLen_; ++n) pulse_[static_cast<size_t>(n)] = 0.0f;
    for (int32_t n = 0; n < len; ++n) pulse_[static_cast<size_t>(n)] += static_cast<float>(shape[static_cast<size_t>(n)] / area);

    active_ = true;
    killing_ = false;
}

void EpVoice::bend(float ratio) noexcept {
    if (ratio == 1.0f) return;
    bendPoles(ar_.data(), ai_.data(), kModes, ratio);
    for (size_t k = 0; k < kModes; ++k) li_[k] = (ar_[k] == 0.0f && ai_[k] == 0.0f) ? 0.0f : li_[k] * ratio;
}

void EpVoice::render(float* out, int32_t frames, const EpPickup& pickup, float damper, float damperStrength) noexcept {
    if (!active_) return;

    // Pickup constants.
    const float g = 0.35f + 2.2f * pickup.proximity * pickup.proximity;
    const float s = 1.1f * pickup.symmetry;
    const float reedC = 0.25f + 0.6f * pickup.proximity;
    // Normalise the magnetic pickup so the small-signal fundamental gain is ~1 whatever the
    // symmetry (s / (s^2+1)^1.5 peaks at 0.385 for s = 0.707).
    const float magNorm = 1.0f / (g * 0.385f);

    for (int32_t n = 0; n < frames; ++n) {
        const float force = (pulsePos_ < pulseLen_) ? pulse_[static_cast<size_t>(pulsePos_++)] : 0.0f;
        float x = 0.0f, xd = 0.0f;
        for (size_t k = 0; k < kModes; ++k) {
            const float r = ar_[k] * zr_[k] - ai_[k] * zi_[k] + cr_[k] * force;
            const float i = ar_[k] * zi_[k] + ai_[k] * zr_[k] + ci_[k] * force;
            zr_[k] = r;
            zi_[k] = i;
            x += r;
            xd += lr_[k] * r - li_[k] * i;  // Re(lambda * z): displacement velocity
        }
        xd *= invOmega0_;

        float y;
        if (type_ == 0) {
            // Magnetic: y = -dPhi/dt = (u+s) / ((u+s)^2 + 1)^1.5 * g * dx/dt.
            const float u = g * x + s;
            const float q = u * u + 1.0f;
            y = u / (q * std::sqrt(q)) * g * xd * magNorm;
        } else {
            // Electrostatic: d/dt [1 / (1 - c u)] with the excursion soft-limited below the plate.
            const float u = 0.85f * std::tanh(reedC * x / 0.85f);
            const float d = 1.0f - u;
            y = 1.6f * reedC * xd / (d * d);  // reed pickups deliver less signal: level-match the tines
        }
        out[n] += y;
    }

    // Dampers / kill once per block.
    const float B = static_cast<float>(frames);
    for (size_t k = 0; k < kModes; ++k) {
        float rate = damp_[k] * damper * damperStrength * B;
        if (killing_) rate += kKillRate * B / static_cast<float>(fs_);
        if (rate > 0.0f) {
            const float m = std::exp(-rate);
            zr_[k] *= m;
            zi_[k] *= m;
        }
    }

    float e = 0.0f;
    for (size_t k = 0; k < kModes; ++k) e += zr_[k] * zr_[k] + zi_[k] * zi_[k];
    energy_ = e;
    if (pulsePos_ >= pulseLen_ && e < kSilence) {
        active_ = false;
        killing_ = false;
        energy_ = 0.0f;
        pulsePos_ = pulseLen_ = 0;
    }
}

}  // namespace hk

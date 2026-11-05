/**
 * @file ToneGenerator.h
 * @brief The 91 tonewheels of an electro-mechanical tonewheel organ.
 *
 * In the real instrument a synchronous motor turns a shaft at constant speed;
 * pairs of gears drive 91 steel wheels with 2-192 teeth past magnetic pickups,
 * each producing a near-sinusoid. Because the gear ratios are integer pairs,
 * the tuning is *almost* equal-tempered — each note is a few tenths of a cent
 * off, which is part of the instrument's sound — so the classic gear ratios are
 * used here rather than exact equal temperament. Wheels are not perfect sines:
 * the lowest octave carries some third harmonic, and wheel levels vary by
 * about +-1 dB from wheel to wheel.
 *
 * All wheels run continuously (as on the real organ); keys and drawbars only
 * change how much of each wheel reaches the output, so every note starts at
 * an arbitrary wheel phase — which is what makes tonewheel key click.
 */
#pragma once

#include <array>
#include <cstdint>

namespace hk {

class ToneGenerator {
public:
    static constexpr int32_t kWheels = 91;

    /** Computes wheel frequencies (scaled from A = 440 to `a4Hz`) and levels. */
    void prepare(double sampleRate, double a4Hz);

    /** Selects what the generators are: 0 tonewheels, 1 transistor dividers, 2 organ pipes. */
    void setType(int32_t type) noexcept { type_ = type; }

    /** Re-tunes all wheels (motor speed change). Cheap; call when A4 changes. */
    void setTuning(double a4Hz) noexcept;

    /**
     * Advances all wheels by one sample and returns sum_w gain[w] * wheel_w.
     * Wheels with zero gain still advance (they never stop turning).
     */
    float tick(const float* gain) noexcept;

    /** Frequency of wheel `w` (0-based). */
    double frequency(int32_t w) const noexcept { return frequency_[static_cast<size_t>(w)]; }

private:
    static constexpr int32_t kTableSize = 4096;
    /** Wheels from here up use the plainer table, which keeps their harmonics below Nyquist. */
    static constexpr int32_t kFirstHighWheel = 48;

    /** The other generator types: wave tables instead of near-sines. */
    float tickShaped(const float* gain) noexcept;

    double fs_ = 48000.0;
    double tuning_ = 1.0;
    std::array<double, kWheels> frequency_{};
    std::array<float, kWheels> phase_{};
    int32_t type_ = 0;
    /** [type - 1][low or high wheels]: transistor and pipe wave shapes. */
    std::array<std::array<std::array<float, kTableSize + 1>, 2>, 2> shaped_{};
    std::array<float, kWheels> increment_{};
    std::array<float, kWheels> level_{};
    std::array<float, kWheels> third_{};  ///< Third-harmonic content.
    std::array<float, kTableSize + 1> sine_{};
};

}  // namespace hk

/**
 * @file EpVoice.h
 * @brief One key of an electro-mechanical piano: tine (or reed), hammer and pickup.
 *
 * Mechanics (per key, a handful of complex modes):
 *   - tine type: the tine's fundamental, its inharmonic cantilever overtones
 *     (~6.3x and ~17.5x — the "bell" of the attack, decaying in well under a
 *     second) and the tonebar, a tuned resonator a few cents off the tine that
 *     prolongs the sustain and makes it beat slowly;
 *   - reed type: a clamped steel reed (fundamental plus a weak 6.3x overtone),
 *     shorter sustain.
 * Excitation: a short hammer pulse (half-sine) whose duration depends on the
 * tip hardness, key position and velocity — the pulse spectrum decides how much
 * bell is excited, so playing harder sounds brighter.
 *
 * Pickup: the output is the time derivative of a *non-linear* function of the
 * tine/reed displacement x, which is where the character comes from:
 *   - magnetic (tine): flux Phi(u) = 1/sqrt((u + s)^2 + 1), u = g x. With the tine
 *     centred (s = 0) Phi is even: the output is mostly the octave; offset tines
 *     give the fundamental plus even harmonics; a close pickup (large g) drives
 *     the curve hard: the "bark" of a hard-played tine piano.
 *   - electrostatic (reed): capacitance ~ 1/(1 - c u): strongly asymmetric, the
 *     reed's nasal growl when hit hard.
 */
#pragma once

#include <array>
#include <cstdint>

namespace hk {

/** Per-strike settings, read from the parameter store at note-on. */
struct EpStrike {
    int32_t type = 0;        ///< 0 = tine, 1 = reed.
    double a4Hz = 440.0;
    double tuneCents = 0.0;  ///< Temperament offset of this key.
    float velocity = 0.7f;
    float velocityCurve = 1.0f;
    float hardness = 0.5f;
    float bell = 0.5f;
    float decay = 1.0f;
    float tonebar = 0.5f;
    float bendRatio = 1.0f;  ///< The pitch wheel now: a new note starts at the bent pitch.
};

/** Pickup settings (live, per block). */
struct EpPickup {
    int32_t type = 0;
    float symmetry = 0.45f;
    float proximity = 0.45f;
};

class EpVoice {
public:
    static constexpr int32_t kModes = 4;
    /** Room for the longest hammer contact (kLongestContactSeconds in the source) at 192 kHz. */
    static constexpr int32_t kPulseCapacity = 1024;

    void prepare(double sampleRate) noexcept { fs_ = sampleRate; }

    /** Strikes key `key` (0 = A0). Re-striking a sounding key adds to its motion. */
    void strike(int32_t key, const EpStrike& s) noexcept;

    /**
     * Renders one block, accumulating the pickup signal into `out`.
     * @param damper 0 (damper off the tine) ... 1 (fully damped).
     */
    void render(float* out, int32_t frames, const EpPickup& pickup, float damper, float damperStrength) noexcept;

    /** Bends the ringing tine by `ratio` (see `bendPoles`). */
    void bend(float ratio) noexcept;

    void kill() noexcept { killing_ = true; }
    bool active() const noexcept { return active_; }
    bool killing() const noexcept { return killing_; }
    float energy() const noexcept { return energy_; }

private:
    double fs_ = 48000.0;
    bool active_ = false;
    bool killing_ = false;
    int32_t type_ = 0;
    float energy_ = 0.0f;
    float invOmega0_ = 0.0f;  ///< Normalises the displacement derivative to displacement units.

    // Mode state and coefficients (complex, as separate real/imag arrays).
    std::array<float, kModes> zr_{}, zi_{};
    std::array<float, kModes> ar_{}, ai_{};   ///< Discrete pole.
    std::array<float, kModes> lr_{}, li_{};   ///< Continuous pole lambda (for d/dt).
    std::array<float, kModes> cr_{}, ci_{};   ///< ZOH input coefficient.
    std::array<float, kModes> damp_{};        ///< Damper decay rate / fs.

    std::array<float, kPulseCapacity> pulse_{};
    int32_t pulsePos_ = 0;
    int32_t pulseLen_ = 0;
};

}  // namespace hk

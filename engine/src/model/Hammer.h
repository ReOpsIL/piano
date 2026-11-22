/**
 * @file Hammer.h
 * @brief Non-linear hammer / string interaction producing the excitation force.
 *
 * Physics
 * -------
 * The hammer is a mass m with a felt layer whose force law is strongly
 * non-linear and hysteretic (Hunt-Crossley form of the Stulov model):
 *
 *     F = K * c^p * (1 + alpha * dc/dt),   c = max(0, y_hammer - y_string)
 *
 * The string at the strike point is modelled as a travelling-wave medium of
 * impedance Z: the force launches waves of velocity F/(2Z) in both directions;
 * they reflect (inverted) at the agraffe and at the bridge and return to the
 * hammer after 2*x0/c and 2*(L-x0)/c. These returning waves are what shapes
 * the multi-bump force pulses of real pianos (and the "throw-off" of the
 * hammer in the treble). The simulation runs oversampled (~384 kHz) because
 * treble contacts last well under a millisecond.
 *
 * The resulting force-versus-time pulse is then applied (linearly) to the
 * modal string model, which carries all the inharmonicity, unison coupling
 * and decay detail. Pulse shape, duration and therefore spectral brightness
 * all depend on hammer speed: that is what makes forte brighter than piano.
 */
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "model/KeyDesign.h"

namespace hk {

/** Per-strike settings (live parameters + performance state). */
struct HammerStrike {
    double speed = 2.0;           ///< Hammer speed at contact (m/s).
    double stiffnessScale = 1.0;  ///< Multiplies the fitted felt stiffness K (hardness knob).
    double exponentOffset = 0.0;  ///< Added to p (hardening knob); K is rescaled to keep mf comparable.
    double massScale = 1.0;       ///< Multiplies the hammer mass.
    double struckStrings = 3.0;   ///< Effective number of struck strings (una corda < string count).
};

/** Excitation force sampled at the audio rate (box-averaged from the oversampled simulation). */
struct ForcePulse {
    static constexpr int32_t kCapacity = 2048;
    std::array<float, kCapacity> force{};  ///< Total force on the unison (N), per audio sample.
    int32_t length = 0;
    double contactMs = 0.0;                ///< Total duration of string contact (incl. re-contacts).
    double firstContactMs = 0.0;           ///< Duration of the first contact (what the felt fit targets).
    double peakForceN = 0.0;
};

class HammerSimulator {
public:
    /** Allocates work buffers for the given audio sample rate. Not real-time safe. */
    explicit HammerSimulator(double sampleRate);

    /**
     * Runs the interaction and writes the force pulse. Real-time safe (no
     * allocation); cost is ~1-4k cheap iterations, i.e. tens of microseconds.
     */
    void simulate(const KeyDesign& key, const HammerStrike& strike, ForcePulse& out) noexcept;

    /**
     * Plucked excitation (harpsichord): the quill pushes the string with the key speed until
     * its bending force reaches the release force, then slips off within a fraction of a
     * millisecond. The slow ramp barely excites vibration; the sudden release leaves every
     * mode ringing with its static deflection, which gives the bright, nearly
     * velocity-independent pluck. Hardness sets the quill's release force and slip time.
     */
    void simulatePluck(const KeyDesign& key, const HammerStrike& strike, ForcePulse& out) noexcept;

    /**
     * Finds the felt stiffness K whose first contact lasts `key.hammer.contactTimeMs` at the
     * reference speed (grid bracket + bisection in log K). Used once per key when building a model.
     */
    double fitStiffness(const KeyDesign& key) noexcept;

    double sampleRate() const noexcept { return fs_; }
    int32_t oversampling() const noexcept { return oversample_; }

private:
    /** Core simulation; if `out` is null only the contact time is measured. Returns contact ms. */
    double run(const KeyDesign& key, const HammerStrike& strike, double stiffness, ForcePulse* out,
               double* firstContactMs = nullptr, bool reflections = true) noexcept;

    double fs_;
    int32_t oversample_;
    double fsSim_;
    std::vector<float> leftWave_, rightWave_;  ///< Outgoing velocity waves (ring buffers).
    uint32_t mask_ = 0;
};

/**
 * Maps a normalised key velocity (0..1) to hammer speed (m/s) with a response-curve exponent.
 * `softest` and `hardest` scale the ends of the speed range (the Softest and Hardest Blow
 * calibrations); the mapping stays exponential between them.
 */
double velocityToHammerSpeed(double velocity, double curve, double softest = 1.0, double hardest = 1.0) noexcept;

}  // namespace hk

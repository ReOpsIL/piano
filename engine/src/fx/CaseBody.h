/**
 * @file CaseBody.h
 * @brief The wooden box: rim, key-bed and the air inside them, ringing with the strings.
 *
 * The strings pull on the bridge, the bridge moves the soundboard, and the soundboard is glued to
 * the rim, so the whole case shakes with every note. A real case radiates low frequencies that the
 * board on its own short-circuits (its front and back cancel), which is much of why a large piano
 * sounds big. It also rings on after the board has stopped.
 *
 * The case is a bank of modes on a logarithmic grid from about 30 to 330 Hz. Each mode is a rotating
 * phasor, excited by the bridge signal sample by sample and by a kick for each hammer strike.
 *
 *  - Residues alternate in sign. Same-sign residues put a deep anti-resonance between every pair of
 *    modes, which is the notched sound of a small box.
 *  - Below 125 Hz the ring time is flat. Above it the time falls as 1/f, the constant loss factor of
 *    wood (about 2 %): a mode cannot ring long in a material that absorbs a fixed share per cycle.
 *  - Mode strength goes with the square root of the decay rate, so the average steady-state level
 *    stays put when the ring time changes, and only the peaks get narrower.
 *
 * Unlike the soundboard this runs live, so its knobs change instantly and need no rebuild. Its cost
 * is a small, fixed number of operations per sample.
 */
#pragma once

#include <array>
#include <cstdint>

namespace hk {

class CaseBody {
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    /**
     * Sets the box. Cheap when nothing changed, and safe while ringing: only the rotation of each
     * mode changes, so a knob sweep cannot click.
     * @param sizeRatio Box size relative to a concert grand; a bigger box has lower modes.
     * @param ringSec Ring time (T60) of the low modes.
     * @param wood -1 soft (damped, dark) to +1 hard (stiff, ringing, more upper modes).
     */
    void setShape(float sizeRatio, float ringSec, float wood) noexcept;

    /** A hammer strike shakes the whole case, whichever key it was. */
    void strike(float amount) noexcept;

    /** Accumulates the case radiation into `left` and `right`, driven by the bridge signal. */
    void process(const float* drive, float level, float* left, float* right, int32_t frames) noexcept;

private:
    static constexpr size_t kModes = 20;

    /** One resonance. */
    struct Mode {
        float re = 0.0f, im = 0.0f;
        float cosine = 1.0f, sine = 0.0f;  ///< Rotation per sample, scaled by the decay.
        float left = 0.0f, right = 0.0f;
        float polarity = 1.0f;  ///< Signed weight of a strike.
        float input = 0.0f;     ///< Signed weight of the bridge drive.
        float baseHz = 100.0f;
        float weight = 1.0f;
    };

    double fs_ = 48000.0;
    std::array<Mode, kModes> modes_{};
    float size_ = -1.0f, ring_ = -1.0f, wood_ = -2.0f;
    bool ringing_ = false;
};

}  // namespace hk

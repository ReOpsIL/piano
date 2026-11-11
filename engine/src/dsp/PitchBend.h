/**
 * @file PitchBend.h
 * @brief The pitch wheel, as each instrument follows it.
 *
 * A wheel sends its position a hundred times a second or so, in steps. Followed as sent, every
 * step would be a small jump in pitch, heard as a zipper. `BendGlide` moves to each new position
 * over a few milliseconds instead, once a block.
 *
 * An oscillator bends by multiplying its frequency. A bank of decaying modes (an electric piano's
 * tine, a mallet's bar, a guitar string) bends by turning each mode's rotation per sample by a
 * little more or less: `bendPoles` scales every pole's angle and keeps its radius, so the notes
 * ring on, decaying as before, at the new pitch. A mode the bend would carry past Nyquist is
 * stopped, because it cannot be represented and would fold back as a wrong partial.
 */
#pragma once

#include <cmath>
#include <cstdint>

namespace hk {

/** The wheel's position in semitones, glided to once a block. */
class BendGlide {
public:
    /** Sets the position to move to, in semitones. */
    void setTarget(float semitones) noexcept { target_ = std::isfinite(semitones) ? semitones : 0.0f; }

    /**
     * Moves one block towards the target, with `coefficient` the share of the distance kept
     * (exp(-block / time)). Returns the pitch ratio this block moved by: 1 when still, so a
     * bank of modes can be turned by the change alone.
     */
    float step(float coefficient) noexcept {
        if (current_ == target_) return 1.0f;
        float next = target_ + (current_ - target_) * coefficient;
        if (std::abs(next - target_) < 1e-3f) next = target_;
        const float ratio = std::exp2((next - current_) / 12.0f);
        current_ = next;
        return ratio;
    }

    /** The pitch ratio now, from no bend. */
    float ratio() const noexcept { return current_ == 0.0f ? 1.0f : std::exp2(current_ / 12.0f); }
    bool bent() const noexcept { return current_ != 0.0f; }

    /** Back to no bend at once (all notes off). */
    void reset() noexcept { current_ = target_ = 0.0f; }

    /** Time for a step of the wheel to be followed: quick enough to feel direct, slow enough to hide steps. */
    static constexpr float kSeconds = 0.008f;

private:
    float target_ = 0.0f;
    float current_ = 0.0f;
};

/**
 * Bends `count` complex poles (real parts `re`, imaginary `im`, one per mode) by `ratio`: each
 * pole's angle is multiplied by it and its radius kept. A pole that would pass `maxAngle`
 * (radians per sample) is set to zero, stopping that mode.
 */
inline void bendPoles(float* re, float* im, int32_t count, float ratio, float maxAngle = 2.8f) noexcept {
    if (ratio == 1.0f) return;
    for (int32_t m = 0; m < count; ++m) {
        const float r = re[m], i = im[m];
        if (r == 0.0f && i == 0.0f) continue;
        const float angle = std::atan2(i, r) * ratio;
        if (angle > maxAngle) {
            re[m] = im[m] = 0.0f;
            continue;
        }
        const float radius = std::sqrt(r * r + i * i);
        re[m] = radius * std::cos(angle);
        im[m] = radius * std::sin(angle);
    }
}

}  // namespace hk

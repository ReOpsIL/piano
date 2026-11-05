/**
 * @file ModalKernel.h
 * @brief The hot loop: advancing banks of complex one-pole modes with SIMD.
 *
 * Every vibrating partial in the engine (string eigenmodes, sympathetic
 * resonators) is a complex state xi updated as  xi <- a * xi + c * x[n]  and
 * contributing Re(xi) to the output. A complex multiply is 4 multiply-adds;
 * with 4-lane vectors and 4 independent groups in flight (to hide FMA
 * latency) a modern core advances several hundred million modes per second.
 */
#pragma once

#include <cstdint>

namespace hk {

/** Largest block the kernels accept (the engine's internal block size). */
inline constexpr int32_t kMaxKernelFrames = 64;

/** Pointers to a structure-of-arrays mode bank. All arrays padded to a multiple of 4. */
struct ModeBankView {
    float* zr;
    float* zi;
    const float* ar;
    const float* ai;
    const float* cr;
    const float* ci;
    int32_t padded;
};

/**
 * Advances the bank by `frames` samples.
 * @param input Per-sample excitation x[n] (force or drive signal), or null for free decay.
 * @param out   Receives (accumulates) sum_k Re(xi_k[n]) for each sample.
 */
void renderModes(const ModeBankView& bank, const float* input, float* out, int32_t frames) noexcept;

/**
 * Like renderModes, with a second excitation: xi <- a xi + c x[n] + d y[n].
 * Used for two-way string coupling (x = hammer force, y = bridge drive from other keys).
 * @param input May be null (no force in this block); `drive` must not be null.
 */
void renderModesDriven(const ModeBankView& bank, const float* dr, const float* di, const float* input,
                       const float* drive, float* out, int32_t frames) noexcept;

/**
 * Multiplies each mode by exp(-rate_k * scale) — used for dampers and fast fades.
 * `rate` may be null, in which case `scale` itself is the (uniform) decay exponent.
 */
void applyModeDamping(float* zr, float* zi, const float* rate, float scale, int32_t padded) noexcept;

/** Sum of |xi_k|^2 over the bank (proportional to the vibrational energy). */
float modeEnergy(const float* zr, const float* zi, int32_t padded) noexcept;

}  // namespace hk

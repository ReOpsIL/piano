/**
 * @file ModalKernel.cpp
 * @brief SIMD implementation of the modal recursions.
 */
#include "voice/ModalKernel.h"

#include <cmath>

#include "dsp/Simd.h"

namespace hk {
namespace {

/** One step of xi <- a*xi + c*x for a 4-mode group; returns the new real parts. */
inline f4 step(f4& zr, f4& zi, f4 ar, f4 ai, f4 cr, f4 ci, f4 x) noexcept {
    // The input term does not depend on the state: keep it off the recursion's critical path.
    const f4 nr = (ar * zr + cr * x) - ai * zi;
    const f4 ni = (ar * zi + ci * x) + ai * zr;
    zr = nr;
    zi = ni;
    return nr;
}

inline f4 stepFree(f4& zr, f4& zi, f4 ar, f4 ai) noexcept {
    const f4 nr = ar * zr - ai * zi;
    const f4 ni = ar * zi + ai * zr;
    zr = nr;
    zi = ni;
    return nr;
}

}  // namespace

void renderModes(const ModeBankView& b, const float* input, float* out, int32_t frames) noexcept {
    alignas(16) f4 acc[kMaxKernelFrames];
    for (int32_t n = 0; n < frames; ++n) acc[n] = splatF4(0.0f);

    int32_t g = 0;
    // Main loop: 16 modes (4 independent groups) per pass to keep the FMA pipelines full.
    for (; g + 16 <= b.padded; g += 16) {
        f4 zr0 = loadF4(b.zr + g), zi0 = loadF4(b.zi + g);
        f4 zr1 = loadF4(b.zr + g + 4), zi1 = loadF4(b.zi + g + 4);
        f4 zr2 = loadF4(b.zr + g + 8), zi2 = loadF4(b.zi + g + 8);
        f4 zr3 = loadF4(b.zr + g + 12), zi3 = loadF4(b.zi + g + 12);
        const f4 ar0 = loadF4(b.ar + g), ai0 = loadF4(b.ai + g);
        const f4 ar1 = loadF4(b.ar + g + 4), ai1 = loadF4(b.ai + g + 4);
        const f4 ar2 = loadF4(b.ar + g + 8), ai2 = loadF4(b.ai + g + 8);
        const f4 ar3 = loadF4(b.ar + g + 12), ai3 = loadF4(b.ai + g + 12);
        if (input != nullptr) {
            const f4 cr0 = loadF4(b.cr + g), ci0 = loadF4(b.ci + g);
            const f4 cr1 = loadF4(b.cr + g + 4), ci1 = loadF4(b.ci + g + 4);
            const f4 cr2 = loadF4(b.cr + g + 8), ci2 = loadF4(b.ci + g + 8);
            const f4 cr3 = loadF4(b.cr + g + 12), ci3 = loadF4(b.ci + g + 12);
            for (int32_t n = 0; n < frames; ++n) {
                const f4 x = splatF4(input[n]);
                const f4 s0 = step(zr0, zi0, ar0, ai0, cr0, ci0, x);
                const f4 s1 = step(zr1, zi1, ar1, ai1, cr1, ci1, x);
                const f4 s2 = step(zr2, zi2, ar2, ai2, cr2, ci2, x);
                const f4 s3 = step(zr3, zi3, ar3, ai3, cr3, ci3, x);
                acc[n] += (s0 + s1) + (s2 + s3);
            }
        } else {
            for (int32_t n = 0; n < frames; ++n) {
                const f4 s0 = stepFree(zr0, zi0, ar0, ai0);
                const f4 s1 = stepFree(zr1, zi1, ar1, ai1);
                const f4 s2 = stepFree(zr2, zi2, ar2, ai2);
                const f4 s3 = stepFree(zr3, zi3, ar3, ai3);
                acc[n] += (s0 + s1) + (s2 + s3);
            }
        }
        storeF4(b.zr + g, zr0); storeF4(b.zi + g, zi0);
        storeF4(b.zr + g + 4, zr1); storeF4(b.zi + g + 4, zi1);
        storeF4(b.zr + g + 8, zr2); storeF4(b.zi + g + 8, zi2);
        storeF4(b.zr + g + 12, zr3); storeF4(b.zi + g + 12, zi3);
    }

    // Remainder: single 4-mode groups.
    for (; g < b.padded; g += 4) {
        f4 zr = loadF4(b.zr + g), zi = loadF4(b.zi + g);
        const f4 ar = loadF4(b.ar + g), ai = loadF4(b.ai + g);
        if (input != nullptr) {
            const f4 cr = loadF4(b.cr + g), ci = loadF4(b.ci + g);
            for (int32_t n = 0; n < frames; ++n) acc[n] += step(zr, zi, ar, ai, cr, ci, splatF4(input[n]));
        } else {
            for (int32_t n = 0; n < frames; ++n) acc[n] += stepFree(zr, zi, ar, ai);
        }
        storeF4(b.zr + g, zr);
        storeF4(b.zi + g, zi);
    }

    for (int32_t n = 0; n < frames; ++n) out[n] += hsum(acc[n]);
}

void renderModesDriven(const ModeBankView& b, const float* dr, const float* di, const float* input,
                       const float* drive, float* out, int32_t frames) noexcept {
    alignas(16) f4 acc[kMaxKernelFrames];
    alignas(16) float x[kMaxKernelFrames];
    for (int32_t n = 0; n < frames; ++n) {
        acc[n] = splatF4(0.0f);
        x[n] = input ? input[n] : 0.0f;
    }
    // Latency matters more than op count here: the excitation u = c x + d y does not depend on
    // the state, so it is formed off the critical path and the recursion through xi is only two
    // fused multiply-adds deep: re = (ar zr + ur) - ai zi. Four independent groups per pass.
    auto step = [](f4& zr, f4& zi, f4 ar, f4 ai, f4 ur, f4 ui) noexcept {
        const f4 nr = (ar * zr + ur) - ai * zi;
        const f4 ni = (ar * zi + ui) + ai * zr;
        zr = nr;
        zi = ni;
        return nr;
    };
    int32_t g = 0;
    for (; g + 16 <= b.padded; g += 16) {
        f4 zr[4], zi[4], ar[4], ai[4], cr[4], ci[4], vr[4], vi[4];
        for (int j = 0; j < 4; ++j) {
            const int32_t o = g + 4 * j;
            zr[j] = loadF4(b.zr + o); zi[j] = loadF4(b.zi + o);
            ar[j] = loadF4(b.ar + o); ai[j] = loadF4(b.ai + o);
            cr[j] = loadF4(b.cr + o); ci[j] = loadF4(b.ci + o);
            vr[j] = loadF4(dr + o);   vi[j] = loadF4(di + o);
        }
        for (int32_t n = 0; n < frames; ++n) {
            const f4 xs = splatF4(x[n]), ys = splatF4(drive[n]);
            const f4 s0 = step(zr[0], zi[0], ar[0], ai[0], cr[0] * xs + vr[0] * ys, ci[0] * xs + vi[0] * ys);
            const f4 s1 = step(zr[1], zi[1], ar[1], ai[1], cr[1] * xs + vr[1] * ys, ci[1] * xs + vi[1] * ys);
            const f4 s2 = step(zr[2], zi[2], ar[2], ai[2], cr[2] * xs + vr[2] * ys, ci[2] * xs + vi[2] * ys);
            const f4 s3 = step(zr[3], zi[3], ar[3], ai[3], cr[3] * xs + vr[3] * ys, ci[3] * xs + vi[3] * ys);
            acc[n] += (s0 + s1) + (s2 + s3);
        }
        for (int j = 0; j < 4; ++j) {
            storeF4(b.zr + g + 4 * j, zr[j]);
            storeF4(b.zi + g + 4 * j, zi[j]);
        }
    }
    for (; g < b.padded; g += 4) {
        f4 zr = loadF4(b.zr + g), zi = loadF4(b.zi + g);
        const f4 ar = loadF4(b.ar + g), ai = loadF4(b.ai + g), cr = loadF4(b.cr + g), ci = loadF4(b.ci + g);
        const f4 vr = loadF4(dr + g), vi = loadF4(di + g);
        for (int32_t n = 0; n < frames; ++n) {
            const f4 xs = splatF4(x[n]), ys = splatF4(drive[n]);
            acc[n] += step(zr, zi, ar, ai, cr * xs + vr * ys, ci * xs + vi * ys);
        }
        storeF4(b.zr + g, zr);
        storeF4(b.zi + g, zi);
    }
    for (int32_t n = 0; n < frames; ++n) out[n] += hsum(acc[n]);
}

void applyModeDamping(float* zr, float* zi, const float* rate, float scale, int32_t padded) noexcept {
    if (rate == nullptr) {
        const float m = std::exp(-scale);
        for (int32_t i = 0; i < padded; ++i) {
            zr[i] *= m;
            zi[i] *= m;
        }
        return;
    }
    for (int32_t i = 0; i < padded; ++i) {
        const float m = std::exp(-rate[i] * scale);
        zr[i] *= m;
        zi[i] *= m;
    }
}

float modeEnergy(const float* zr, const float* zi, int32_t padded) noexcept {
    f4 acc = splatF4(0.0f);
    for (int32_t i = 0; i < padded; i += 4) {
        const f4 r = loadF4(zr + i), m = loadF4(zi + i);
        acc += r * r + m * m;
    }
    return hsum(acc);
}

}  // namespace hk

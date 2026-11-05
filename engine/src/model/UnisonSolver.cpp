/**
 * @file UnisonSolver.cpp
 * @brief Secular-equation eigen solver for the coupled unison (see header).
 */
#include "model/UnisonSolver.h"

#include <algorithm>
#include <cmath>

namespace hk {
namespace {

/** Evaluates the monic secular polynomial P(lambda) for S strings. */
cplx secularPolynomial(int32_t S, const std::array<cplx, 3>& d, cplx kappa, cplx x) noexcept {
    cplx prod = 1.0;
    for (int32_t s = 0; s < S; ++s) prod *= (x - d[s]);
    cplx sum = 0.0;
    for (int32_t s = 0; s < S; ++s) {
        cplx term = 1.0;
        for (int32_t j = 0; j < S; ++j) {
            if (j != s) term *= (x - d[j]);
        }
        sum += term;
    }
    return prod - kappa * sum;
}

/** Durand-Kerner simultaneous root finding for the (monic) degree-S polynomial. */
std::array<cplx, 3> findRoots(int32_t S, const std::array<cplx, 3>& d, cplx kappa) noexcept {
    std::array<cplx, 3> r{};
    // Start near the uncoupled frequencies, nudged apart so the iteration can separate them.
    const double scale = std::abs(kappa) + 1e-9;
    for (int32_t s = 0; s < S; ++s) {
        r[s] = d[s] + kappa + cplx(0.37, 0.91) * scale * (0.3 + 0.2 * s);
    }
    for (int iter = 0; iter < 200; ++iter) {
        double maxStep = 0.0;
        for (int32_t s = 0; s < S; ++s) {
            cplx denom = 1.0;
            for (int32_t j = 0; j < S; ++j) {
                if (j != s) denom *= (r[s] - r[j]);
            }
            if (std::abs(denom) < 1e-300) denom = 1e-300;
            const cplx step = secularPolynomial(S, d, kappa, r[s]) / denom;
            r[s] -= step;
            maxStep = std::max(maxStep, std::abs(step));
        }
        if (maxStep < 1e-13 * (1.0 + std::abs(r[0]))) break;
    }
    return r;
}

}  // namespace

UnisonModes solveUnison(int32_t strings, const std::array<cplx, 3>& dIn, cplx kappa) noexcept {
    UnisonModes out;
    const int32_t S = std::clamp(strings, 1, 3);
    out.count = S;

    if (S == 1) {
        out.lambda[0] = dIn[0] + kappa;
        out.vec[0][0] = 1.0;
        return out;
    }

    // Guarantee distinct uncoupled frequencies: perfectly equal strings make the
    // eigenvector formula 1/(lambda - d_s) singular. A 1e-7 relative split is inaudible.
    std::array<cplx, 3> d = dIn;
    for (int32_t s = 1; s < S; ++s) {
        for (int32_t j = 0; j < s; ++j) {
            if (std::abs(d[s] - d[j]) < 1e-9 * (std::abs(d[s].imag()) + 1.0)) {
                d[s] += cplx(0.0, 1e-7 * (std::abs(d[s].imag()) + 1.0) * (s + 1));
            }
        }
    }

    const std::array<cplx, 3> roots = findRoots(S, d, kappa);
    for (int32_t k = 0; k < S; ++k) {
        out.lambda[k] = roots[k];
        cplx norm2 = 0.0;
        for (int32_t s = 0; s < S; ++s) {
            out.vec[k][s] = 1.0 / (roots[k] - d[s]);
            norm2 += out.vec[k][s] * out.vec[k][s];  // complex-symmetric normalisation: v^T v
        }
        const cplx scale = 1.0 / std::sqrt(norm2);
        for (int32_t s = 0; s < S; ++s) out.vec[k][s] *= scale;
    }
    return out;
}

}  // namespace hk

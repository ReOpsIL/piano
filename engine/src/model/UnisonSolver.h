/**
 * @file UnisonSolver.h
 * @brief Eigen-analysis of 1-3 piano strings coupled through a common bridge.
 *
 * Why this matters
 * ----------------
 * The characteristic piano envelope — a loud "prompt sound" that decays fast
 * followed by a long, quiet "aftersound", with slow beats in between — comes
 * from the 2-3 strings of a unison being coupled through the moving bridge
 * (Weinreich 1977). When the strings vibrate in phase they push the bridge
 * together and lose energy quickly; out-of-phase components barely move the
 * bridge and ring on. Slight mistuning mixes these modes.
 *
 * Model
 * -----
 * For one partial, the complex amplitudes z_s of the S strings obey
 *
 *     dz/dt = A z,   A = diag(d_s) + kappa * 1 1^T
 *
 * with d_s = -sigma_s + i*omega_s (each string's own decay and frequency) and
 * kappa = -sigma_b * (1 + i*rho) the bridge coupling (sigma_b = 2 f0 Z Re(Y)).
 * A is complex *symmetric*, so its eigenvectors satisfy V^-1 = V^T once
 * normalised with v^T v = 1 (no conjugation). The eigenvalues are the roots of
 * the secular equation 1 = kappa * sum_s 1/(lambda - d_s), i.e. of the
 * degree-S polynomial prod(lambda - d_s) - kappa * sum_s prod_{j!=s}(lambda - d_j),
 * and the eigenvectors are v_s ∝ 1/(lambda - d_s).
 *
 * The synthesiser then runs one complex damped oscillator per eigenvalue,
 * with input/output weights obtained by projecting the hammer force and the
 * bridge force onto the eigenvectors (see KeyModel.cpp).
 */
#pragma once

#include <array>
#include <complex>
#include <cstdint>

namespace hk {

using cplx = std::complex<double>;

struct UnisonModes {
    int32_t count = 0;
    std::array<cplx, 3> lambda{};               ///< Eigenvalues (decay rate = -Re, angular freq = Im).
    std::array<std::array<cplx, 3>, 3> vec{};   ///< vec[k][s]: eigenvector k, component for string s.
};

/**
 * Solves the coupled unison for one partial.
 * @param strings Number of strings S (1..3).
 * @param d       Uncoupled complex frequencies d_s = -sigma_s + i omega_s.
 * @param kappa   Bridge coupling coefficient.
 */
UnisonModes solveUnison(int32_t strings, const std::array<cplx, 3>& d, cplx kappa) noexcept;

}  // namespace hk

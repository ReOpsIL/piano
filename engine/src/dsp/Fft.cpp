/**
 * @file Fft.cpp
 * @brief Implementation of RealFft (see header for the algorithm overview).
 */
#include "dsp/Fft.h"

#include <cassert>
#include <cmath>

#include "dsp/MathUtil.h"

namespace hk {

RealFft::RealFft(size_t size) : n_(size), m_(size / 2) {
    assert(size >= 4 && (size & (size - 1)) == 0 && "FFT size must be a power of two");

    // Bit-reversal permutation for the size-m complex transform.
    uint32_t bits = 0;
    while ((size_t{1} << bits) < m_) ++bits;
    bitReverse_.resize(m_);
    for (uint32_t i = 0; i < m_; ++i) {
        uint32_t r = 0;
        for (uint32_t b = 0; b < bits; ++b) r |= ((i >> b) & 1u) << (bits - 1 - b);
        bitReverse_[i] = r;
    }

    cosTable_.resize(m_ / 2 + 1);
    sinTable_.resize(m_ / 2 + 1);
    for (size_t j = 0; j <= m_ / 2; ++j) {
        const double a = -kTwoPi * static_cast<double>(j) / static_cast<double>(m_);
        cosTable_[j] = static_cast<float>(std::cos(a));
        sinTable_[j] = static_cast<float>(std::sin(a));
    }

    splitCos_.resize(m_ + 1);
    splitSin_.resize(m_ + 1);
    for (size_t k = 0; k <= m_; ++k) {
        const double a = -kTwoPi * static_cast<double>(k) / static_cast<double>(n_);
        splitCos_[k] = static_cast<float>(std::cos(a));
        splitSin_[k] = static_cast<float>(std::sin(a));
    }

    workRe_.resize(m_);
    workIm_.resize(m_);
}

void RealFft::complexFft(bool inverse) noexcept {
    float* re = workRe_.data();
    float* im = workIm_.data();

    for (size_t i = 0; i < m_; ++i) {
        const size_t j = bitReverse_[i];
        if (j > i) {
            std::swap(re[i], re[j]);
            std::swap(im[i], im[j]);
        }
    }

    const float sign = inverse ? -1.0f : 1.0f;  // inverse uses conjugated twiddles
    for (size_t len = 2; len <= m_; len <<= 1) {
        const size_t half = len >> 1;
        const size_t step = m_ / len;
        for (size_t i = 0; i < m_; i += len) {
            for (size_t j = 0; j < half; ++j) {
                const float wr = cosTable_[j * step];
                const float wi = sign * sinTable_[j * step];
                const size_t a = i + j;
                const size_t b = a + half;
                const float vr = re[b] * wr - im[b] * wi;
                const float vi = re[b] * wi + im[b] * wr;
                re[b] = re[a] - vr;
                im[b] = im[a] - vi;
                re[a] += vr;
                im[a] += vi;
            }
        }
    }
}

void RealFft::forward(const float* input, float* re, float* im) noexcept {
    // Pack even samples into the real part and odd samples into the imaginary part.
    for (size_t k = 0; k < m_; ++k) {
        workRe_[k] = input[2 * k];
        workIm_[k] = input[2 * k + 1];
    }
    complexFft(false);

    // Split: X[k] = E[k] + W^k O[k], with E/O recovered from Z[k] and conj(Z[m-k]).
    for (size_t k = 0; k <= m_; ++k) {
        const size_t a = (k == m_) ? 0 : k;
        const size_t b = (k == 0) ? 0 : m_ - k;
        const float zr = workRe_[a], zi = workIm_[a];
        const float cr = workRe_[b], ci = -workIm_[b];  // conj(Z[m-k])
        const float er = 0.5f * (zr + cr), ei = 0.5f * (zi + ci);
        // O = (Z - conj(Z[m-k])) / (2i)  ->  (dr + i di) / (2i) = (di - i dr) / 2
        const float dr = zr - cr, di = zi - ci;
        const float orr = 0.5f * di, oi = -0.5f * dr;
        const float wr = splitCos_[k], wi = splitSin_[k];
        re[k] = er + (orr * wr - oi * wi);
        im[k] = ei + (orr * wi + oi * wr);
    }
}

void RealFft::inverse(const float* re, const float* im, float* output) noexcept {
    // Merge: E = (X[k] + conj(X[m-k]))/2, O = W^-k (X[k] - conj(X[m-k]))/2, Z = E + iO.
    for (size_t k = 0; k < m_; ++k) {
        const float xr = re[k], xi = im[k];
        const float cr = re[m_ - k], ci = -im[m_ - k];
        const float er = 0.5f * (xr + cr), ei = 0.5f * (xi + ci);
        const float dr = 0.5f * (xr - cr), di = 0.5f * (xi - ci);
        const float wr = splitCos_[k], wi = -splitSin_[k];  // W^-k
        const float orr = dr * wr - di * wi;
        const float oi = dr * wi + di * wr;
        workRe_[k] = er - oi;  // E + i*O
        workIm_[k] = ei + orr;
    }
    complexFft(true);

    const float scale = 1.0f / static_cast<float>(m_);
    for (size_t k = 0; k < m_; ++k) {
        output[2 * k] = workRe_[k] * scale;
        output[2 * k + 1] = workIm_[k] * scale;
    }
}

}  // namespace hk

/**
 * @file Fft.h
 * @brief Compact real-input FFT (power-of-two sizes) for the convolution engine.
 *
 * A size-N real transform is computed with one size-N/2 complex radix-2 FFT
 * plus a split/merge post-processing step. Spectra are stored as split
 * real/imaginary arrays of N/2 + 1 bins (DC ... Nyquist). Twiddle factors and
 * the bit-reversal table are precomputed in the constructor, so the
 * transforms themselves never allocate and are safe on the audio thread.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace hk {

class RealFft {
public:
    /** @param size Transform length N, a power of two >= 4. */
    explicit RealFft(size_t size);

    size_t size() const noexcept { return n_; }
    size_t numBins() const noexcept { return n_ / 2 + 1; }

    /** Forward transform (unnormalised): N real samples -> N/2+1 complex bins. */
    void forward(const float* input, float* re, float* im) noexcept;

    /** Inverse transform (normalised by 1/N): N/2+1 bins -> N real samples. */
    void inverse(const float* re, const float* im, float* output) noexcept;

private:
    /** In-place complex FFT of size m_ on (workRe_, workIm_). */
    void complexFft(bool inverse) noexcept;

    size_t n_;   ///< Real transform size.
    size_t m_;   ///< Complex transform size (n_/2).
    std::vector<uint32_t> bitReverse_;
    std::vector<float> cosTable_, sinTable_;      ///< e^{-2 pi i j / m}, j < m/2.
    std::vector<float> splitCos_, splitSin_;      ///< e^{-2 pi i k / n}, k <= m.
    std::vector<float> workRe_, workIm_;
};

}  // namespace hk

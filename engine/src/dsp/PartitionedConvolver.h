/**
 * @file PartitionedConvolver.h
 * @brief Zero-latency uniformly-partitioned overlap-save (UPOLS) convolution.
 *
 * The soundboard is simulated by convolving the string/bridge signal with a
 * synthesised soundboard impulse response (0.3-0.7 s). Direct convolution
 * would cost tens of thousands of multiply-adds per sample; UPOLS splits the
 * IR into partitions of the engine block size B, transforms each partition
 * once (ConvolutionKernel, built off the audio thread) and convolves in the
 * frequency domain with a frequency-domain delay line (FDL) of past input
 * spectra. Because the engine produces its input in blocks of exactly B
 * samples, no extra latency is added.
 */
#pragma once

#include <cstddef>
#include <memory>
#include <vector>

#include "dsp/Fft.h"
#include "dsp/Simd.h"

namespace hk {

/**
 * Frequency-domain representation of an impulse response, split into
 * partitions of `blockSize` samples. Immutable once built; shared with the
 * audio thread by pointer.
 */
class ConvolutionKernel {
public:
    /** Transforms `ir` (length `length`) into partitions for block size `blockSize`. */
    ConvolutionKernel(const float* ir, size_t length, size_t blockSize);

    size_t blockSize() const noexcept { return blockSize_; }
    size_t numPartitions() const noexcept { return numPartitions_; }
    size_t binStride() const noexcept { return binStride_; }
    const float* re(size_t partition) const noexcept { return re_.data() + partition * binStride_; }
    const float* im(size_t partition) const noexcept { return im_.data() + partition * binStride_; }

private:
    size_t blockSize_;
    size_t numPartitions_;
    size_t binStride_;  ///< B+1 bins padded to the SIMD width.
    AlignedBuffer re_, im_;
};

class PartitionedConvolver {
public:
    /**
     * Allocates state. Must be called (off the audio thread) before process().
     * @param blockSize      Samples per process() call (power of two).
     * @param maxPartitions  Largest kernel (in partitions) that will be used.
     */
    void prepare(size_t blockSize, size_t maxPartitions);

    /** Selects the kernel to use (may be null for silence). Audio thread; O(1). */
    void setKernel(const ConvolutionKernel* kernel) noexcept { kernel_ = kernel; }

    /** Clears the input history. */
    void reset() noexcept;

    /** Convolves one block of `blockSize` samples. in and out may alias. */
    void process(const float* in, float* out) noexcept;

private:
    size_t blockSize_ = 0;
    size_t numBins_ = 0;
    size_t binStride_ = 0;
    size_t maxPartitions_ = 0;
    size_t fdlPos_ = 0;
    const ConvolutionKernel* kernel_ = nullptr;
    std::unique_ptr<RealFft> fft_;
    std::vector<float> frame_;      ///< Sliding 2B input window.
    std::vector<float> timeOut_;    ///< 2B inverse-FFT output.
    AlignedBuffer fdlRe_, fdlIm_;   ///< maxPartitions x binStride input spectra.
    AlignedBuffer accRe_, accIm_;   ///< Spectral accumulator.
};

}  // namespace hk

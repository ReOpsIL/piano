/**
 * @file PartitionedConvolver.cpp
 * @brief UPOLS convolution implementation.
 */
#include "dsp/PartitionedConvolver.h"

#include <algorithm>
#include <cstring>

namespace hk {

ConvolutionKernel::ConvolutionKernel(const float* ir, size_t length, size_t blockSize)
    : blockSize_(blockSize),
      numPartitions_(std::max<size_t>(1, (length + blockSize - 1) / blockSize)),
      binStride_(padToSimd(blockSize + 1)) {
    re_.resize(numPartitions_ * binStride_);
    im_.resize(numPartitions_ * binStride_);

    RealFft fft(2 * blockSize);
    std::vector<float> frame(2 * blockSize, 0.0f);
    for (size_t p = 0; p < numPartitions_; ++p) {
        // Overlap-save: each partition occupies the first half of a zero-padded 2B frame.
        std::fill(frame.begin(), frame.end(), 0.0f);
        const size_t start = p * blockSize;
        const size_t count = std::min(blockSize, length > start ? length - start : 0);
        if (count > 0) std::memcpy(frame.data(), ir + start, count * sizeof(float));
        fft.forward(frame.data(), re_.data() + p * binStride_, im_.data() + p * binStride_);
    }
}

void PartitionedConvolver::prepare(size_t blockSize, size_t maxPartitions) {
    blockSize_ = blockSize;
    numBins_ = blockSize + 1;
    binStride_ = padToSimd(numBins_);
    maxPartitions_ = std::max<size_t>(1, maxPartitions);
    fft_ = std::make_unique<RealFft>(2 * blockSize);
    frame_.assign(2 * blockSize, 0.0f);
    timeOut_.assign(2 * blockSize, 0.0f);
    fdlRe_.resize(maxPartitions_ * binStride_);
    fdlIm_.resize(maxPartitions_ * binStride_);
    accRe_.resize(binStride_);
    accIm_.resize(binStride_);
    fdlPos_ = 0;
}

void PartitionedConvolver::reset() noexcept {
    std::fill(frame_.begin(), frame_.end(), 0.0f);
    fdlRe_.clear();
    fdlIm_.clear();
    fdlPos_ = 0;
}

void PartitionedConvolver::process(const float* in, float* out) noexcept {
    const size_t B = blockSize_;

    // Slide the 2B input window and append the new block.
    std::memmove(frame_.data(), frame_.data() + B, B * sizeof(float));
    std::memcpy(frame_.data() + B, in, B * sizeof(float));

    if (kernel_ == nullptr || kernel_->blockSize() != B) {
        std::memset(out, 0, B * sizeof(float));
        return;
    }

    // Newest input spectrum goes to the current FDL slot.
    float* slotRe = fdlRe_.data() + fdlPos_ * binStride_;
    float* slotIm = fdlIm_.data() + fdlPos_ * binStride_;
    fft_->forward(frame_.data(), slotRe, slotIm);

    // Accumulate X_{t-p} * H_p over all partitions (complex multiply-accumulate).
    accRe_.clear();
    accIm_.clear();
    const size_t parts = std::min(kernel_->numPartitions(), maxPartitions_);
    float* __restrict ar = accRe_.data();
    float* __restrict ai = accIm_.data();
    for (size_t p = 0; p < parts; ++p) {
        const size_t slot = (fdlPos_ + maxPartitions_ - p) % maxPartitions_;
        const float* __restrict xr = fdlRe_.data() + slot * binStride_;
        const float* __restrict xi = fdlIm_.data() + slot * binStride_;
        const float* __restrict hr = kernel_->re(p);
        const float* __restrict hi = kernel_->im(p);
        for (size_t k = 0; k < binStride_; k += kSimdWidth) {
            const f4 vxr = loadF4(xr + k), vxi = loadF4(xi + k);
            const f4 vhr = loadF4(hr + k), vhi = loadF4(hi + k);
            storeF4(ar + k, loadF4(ar + k) + vxr * vhr - vxi * vhi);
            storeF4(ai + k, loadF4(ai + k) + vxr * vhi + vxi * vhr);
        }
    }

    fft_->inverse(ar, ai, timeOut_.data());
    std::memcpy(out, timeOut_.data() + B, B * sizeof(float));  // last B samples are valid

    fdlPos_ = (fdlPos_ + 1) % maxPartitions_;
}

}  // namespace hk

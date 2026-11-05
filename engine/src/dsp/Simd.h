/**
 * @file Simd.h
 * @brief Portable 4-lane float vector used by the hot modal-synthesis loops.
 *
 * Uses the Clang/GCC vector extension, which lowers to NEON on Apple Silicon
 * and SSE on x86 without any intrinsics. Arrays processed with `f4` must be
 * padded to a multiple of 4 floats and 16-byte aligned (see AlignedBuffer).
 */
#pragma once

#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <new>

namespace hk {

#if defined(__clang__)
using f4 = float __attribute__((ext_vector_type(4)));
#else
using f4 = float __attribute__((vector_size(16)));
#endif

inline constexpr size_t kSimdWidth = 4;

/** Rounds n up to the next multiple of the SIMD width. */
constexpr size_t padToSimd(size_t n) noexcept { return (n + kSimdWidth - 1) & ~(kSimdWidth - 1); }

inline f4 loadF4(const float* p) noexcept {
    f4 v;
    std::memcpy(&v, p, sizeof(f4));
    return v;
}

inline void storeF4(float* p, f4 v) noexcept { std::memcpy(p, &v, sizeof(f4)); }

inline f4 splatF4(float x) noexcept { return f4{x, x, x, x}; }

/** Horizontal sum of the 4 lanes. */
inline float hsum(f4 v) noexcept { return (v[0] + v[1]) + (v[2] + v[3]); }

/**
 * Fixed-size, 64-byte aligned float buffer. Allocation happens only in the
 * constructor/resize (never on the audio thread); the contents are zeroed.
 */
class AlignedBuffer {
public:
    AlignedBuffer() = default;
    explicit AlignedBuffer(size_t count) { resize(count); }
    ~AlignedBuffer() { release(); }

    AlignedBuffer(const AlignedBuffer&) = delete;
    AlignedBuffer& operator=(const AlignedBuffer&) = delete;
    AlignedBuffer(AlignedBuffer&& o) noexcept : data_(o.data_), size_(o.size_) {
        o.data_ = nullptr;
        o.size_ = 0;
    }
    AlignedBuffer& operator=(AlignedBuffer&& o) noexcept {
        if (this != &o) {
            release();
            data_ = o.data_;
            size_ = o.size_;
            o.data_ = nullptr;
            o.size_ = 0;
        }
        return *this;
    }

    /** Reallocates to `count` zeroed floats (rounded up to the SIMD width). */
    void resize(size_t count) {
        release();
        size_ = padToSimd(count);
        if (size_ == 0) return;
        data_ = static_cast<float*>(::operator new[](size_ * sizeof(float), std::align_val_t{64}));
        clear();
    }

    void clear() noexcept {
        if (data_) std::memset(data_, 0, size_ * sizeof(float));
    }

    float* data() noexcept { return data_; }
    const float* data() const noexcept { return data_; }
    size_t size() const noexcept { return size_; }
    float& operator[](size_t i) noexcept { return data_[i]; }
    const float& operator[](size_t i) const noexcept { return data_[i]; }

private:
    void release() noexcept {
        if (data_) ::operator delete[](data_, std::align_val_t{64});
        data_ = nullptr;
        size_ = 0;
    }

    float* data_ = nullptr;
    size_t size_ = 0;
};

}  // namespace hk

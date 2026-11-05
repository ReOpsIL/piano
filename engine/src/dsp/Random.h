/**
 * @file Random.h
 * @brief Tiny deterministic random number generators.
 *
 * The physical model uses pseudo-random variation (soundboard mode layout,
 * per-partial bridge admittance, unison detuning) that must be identical on
 * every rebuild so a given parameter set always sounds the same. Hence a
 * seeded generator instead of std::random_device.
 */
#pragma once

#include <cmath>
#include <cstdint>

namespace hk {

/** xoshiro128+ style generator: fast, small state, good enough for audio. */
class Random {
public:
    explicit Random(uint64_t seed = 0x9E3779B97F4A7C15ull) noexcept { reseed(seed); }

    void reseed(uint64_t seed) noexcept {
        // SplitMix64 to spread the seed over the state.
        for (uint32_t& s : state_) {
            seed += 0x9E3779B97F4A7C15ull;
            uint64_t z = seed;
            z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
            z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
            s = static_cast<uint32_t>((z ^ (z >> 31)) >> 16) | 1u;
        }
    }

    uint32_t nextU32() noexcept {
        const uint32_t result = state_[0] + state_[3];
        const uint32_t t = state_[1] << 9;
        state_[2] ^= state_[0];
        state_[3] ^= state_[1];
        state_[1] ^= state_[2];
        state_[0] ^= state_[3];
        state_[2] ^= t;
        state_[3] = (state_[3] << 11) | (state_[3] >> 21);
        return result;
    }

    /** Uniform in [0, 1). */
    double uniform() noexcept { return (nextU32() >> 8) * (1.0 / 16777216.0); }

    /** Uniform in [-1, 1). */
    float bipolar() noexcept { return static_cast<float>(uniform() * 2.0 - 1.0); }

    /** Standard normal (Box-Muller). */
    double gaussian() noexcept {
        const double u1 = uniform() + 1e-12;
        const double u2 = uniform();
        return std::sqrt(-2.0 * std::log(u1)) * std::cos(6.283185307179586 * u2);
    }

private:
    uint32_t state_[4]{};
};

/** Hashes integers into a 64-bit seed (for per-key / per-partial deterministic variation). */
constexpr uint64_t hashSeed(uint64_t a, uint64_t b = 0, uint64_t c = 0) noexcept {
    uint64_t h = 0xCBF29CE484222325ull;
    for (uint64_t v : {a, b, c}) {
        h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
        h *= 0x100000001B3ull;
    }
    return h;
}

}  // namespace hk

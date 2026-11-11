/**
 * @file Particles.h
 * @brief Granular instrument: each held note is a cloud of tiny sound grains.
 *
 * A grain is a few milliseconds to a second of tone under a smooth window. Played sparsely they
 * are separate glints; played densely they fuse into a shimmering texture whose timbre no single
 * oscillator could produce, because every grain has its own pitch, pan and start time.
 *
 * Grains live in a fixed pool, so the audio thread never allocates. When the pool is full new
 * grains are skipped, which only thins a very dense cloud. Level is normalised by the expected
 * overlap (density times size), since uncorrelated grains add as power: otherwise Density and Size
 * would really be volume knobs.
 *
 * Tables are band-limited to a few harmonics, so high notes stay clean.
 */
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/Parameters.h"
#include "dsp/PitchBend.h"
#include "dsp/Random.h"
#include "instruments/Instrument.h"

namespace hk {

struct LiveBuffer;

class Particles final : public Instrument {
public:
    Particles(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setPedal(Pedal pedal, float value) noexcept override;
    void setPitchBend(float semitones) noexcept override { bend_.setTarget(semitones); }
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    bool isSilent() const noexcept override { return activeClouds_ == 0 && activeGrains_ == 0; }
    int32_t activeVoices() const noexcept override { return activeClouds_; }
    float keyLevel(int32_t key) const noexcept override;
    /** The sound of the other parts, read by the Live source. */
    void setLiveBuffer(const LiveBuffer* buffer) noexcept { live_ = buffer; }

private:
    static constexpr int32_t kMaxGrains = 192;
    static constexpr int32_t kTableSize = 2048;
    static constexpr int32_t kWindowSize = 1024;
    static constexpr int32_t kNumSources = 5;

    static constexpr int32_t kLiveSource = 5;

    struct Cloud {
        float level = 0.0f;      ///< Bloom and fade envelope.
        float velocity = 0.0f;
        double hz = 440.0;
        float pending = 0.0f;    ///< Grains owed to the density, carried between blocks.
        bool held = false;       ///< Key down, or kept by the sustain pedal.
        bool active = false;
    };

    struct Grain {
        double phase = 0.0, increment = 0.0;
        float position = 0.0f, step = 0.0f;  ///< Through the window, 0..1.
        float left = 0.0f, right = 0.0f;
        int32_t source = 0;
    };

    void spawn(const Cloud& cloud, float gain) noexcept;

    const ParameterStore& params_;
    double fs_;
    Random rng_{0x6A41A5ull};
    std::array<Cloud, kNumKeys> clouds_{};
    BendGlide bend_;
    std::array<bool, kNumKeys> keyDown_{};
    std::array<Grain, kMaxGrains> grains_{};
    std::vector<float> tables_;  ///< kNumSources tables of kTableSize + 1 samples.
    std::vector<float> window_;
    float sustain_ = 0.0f;
    int32_t activeGrains_ = 0, activeClouds_ = 0;
    const LiveBuffer* live_ = nullptr;
};

}  // namespace hk

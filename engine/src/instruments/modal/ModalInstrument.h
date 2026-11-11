/**
 * @file ModalInstrument.h
 * @brief Mallets, bells and plucked strings: anything that is struck once and then rings.
 *
 * A bar, a bell or a plucked string is a set of decaying sine waves, and what tells them apart is
 * where those modes sit and how the strike shares its energy among them. A free bar's modes are
 * far from harmonic (1, 2.76, 5.40), which is the sound of a glockenspiel. A vibraphone bar is
 * undercut to bring them to 1, 4, 10. Strings are nearly harmonic, and where they are plucked
 * decides which harmonics are missing: at a third of the length, every third one.
 *
 * Each mode is a complex number rotated once per sample. It starts at zero output, so a strike
 * cannot click, and a re-strike adds to a ringing bar as a real mallet does.
 *
 * The hardness of the mallet is a low-pass on the strike. It also follows velocity, so harder
 * playing is brighter as well as louder, which is most of what makes these sound alive.
 */
#pragma once

#include <array>
#include <cstdint>

#include "core/Parameters.h"
#include "dsp/PitchBend.h"
#include "dsp/Random.h"
#include "instruments/Instrument.h"

namespace hk {

class ModalInstrument final : public Instrument {
public:
    ModalInstrument(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setPedal(Pedal pedal, float value) noexcept override;
    void setPitchBend(float semitones) noexcept override { bend_.setTarget(semitones); }
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    int32_t shedVoices(int32_t count) noexcept override;
    bool isSilent() const noexcept override { return activeVoices_ == 0; }
    int32_t activeVoices() const noexcept override { return activeVoices_; }
    float keyLevel(int32_t key) const noexcept override;

private:
    static constexpr int32_t kMaxModes = 16;

    struct Voice {
        std::array<float, kMaxModes> re{}, im{};           ///< Mode states; `im` is the output.
        std::array<float, kMaxModes> cosine{}, sine{};     ///< Rotation per sample, decay included.
        int32_t modes = 0;
        float left = 0.0f, right = 0.0f;
        float level = 0.0f;       ///< Recent peak, for meters and stealing.
        float damping = 1.0f;     ///< Gain per block from the damper or a steal; 1 while ringing.
        float noise = 0.0f;       ///< Mallet contact noise, decaying.
        bool held = false;        ///< Key down, or kept by the pedal.
        bool active = false;
    };

    void strike(Voice& voice, int32_t key, float velocity) noexcept;
    void release(Voice& voice) noexcept;
    int32_t limitVoices() noexcept;
    /** Gain per block of a voice being stolen. At or below it, a voice is already on its way out. */
    float stealDamping() const noexcept;

    const ParameterStore& params_;
    double fs_;
    std::array<Voice, kNumKeys> voices_{};
    BendGlide bend_;
    std::array<bool, kNumKeys> keyHeld_{};
    float pedal_ = 0.0f;
    double tremoloPhase_ = 0.0;
    int32_t activeVoices_ = 0;
    Random noise_{0x5EEDull};
};

}  // namespace hk

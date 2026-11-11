/**
 * @file TonewheelOrgan.h
 * @brief Tonewheel organ instrument: manual, drawbars, percussion, click, vibrato, preamp, rotary.
 *
 * Signal path:
 *   key contacts (9 per key, bouncing) -> per-wheel busbar gains -> ToneGenerator (91 wheels)
 *   + percussion (single-trigger decaying 2nd/3rd harmonic) + contact click + leakage
 *   -> ScannerVibrato -> tube preamp (drive, tone) -> swell -> RotarySpeaker (stereo)
 *
 * A key closes nine contacts, one per drawbar busbar; each connects the wheel of
 * that harmonic (with foldback at the top of the generator) through the drawbar's
 * level (each drawbar step is ~3 dB). The contacts close a few milliseconds
 * apart and bounce, and since the wheels are spinning the waveforms start at
 * arbitrary phases — together that is the organ's characteristic key click.
 */
#pragma once

#include <array>
#include <cstdint>

#include "core/Parameters.h"
#include "dsp/Filters.h"
#include "dsp/PitchBend.h"
#include "dsp/Random.h"
#include "dsp/Simd.h"
#include "instruments/Instrument.h"
#include "instruments/organ/RotarySpeaker.h"
#include "instruments/organ/ScannerVibrato.h"
#include "instruments/organ/ToneGenerator.h"

namespace hk {

class TonewheelOrgan final : public Instrument {
public:
    static constexpr int32_t kManualKeys = 61;  ///< C2 ... C7.
    static constexpr int32_t kDrawbars = 9;

    TonewheelOrgan(const ParameterStore& params, double sampleRate);

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setExpression(float value) noexcept override { expression_.setTarget(0.08f + 0.92f * value); }
    /** Bends the whole generator, as a change of motor speed would: every wheel turns faster. */
    void setPitchBend(float semitones) noexcept override { bend_.setTarget(semitones); }
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    bool isSilent() const noexcept override { return silentBlocks_ > 600; }
    int32_t activeVoices() const noexcept override { return heldCount_; }
    float keyLevel(int32_t key) const noexcept override;

    /** Manual key (0..60) sounding for 88-key index `key` (folded by octaves into C2..C7). */
    static int32_t manualKey(int32_t key) noexcept;
    /** Tonewheel (0..90) feeding drawbar `bar` of manual key `k`, with top foldback. */
    static int32_t wheelFor(int32_t k, int32_t bar) noexcept;

private:
    struct Contact {
        int64_t time;   ///< Absolute sample time at which the contact changes.
        int16_t key;
        int8_t bar;
        bool close;
        bool bounce;    ///< An opening that is part of a closing contact's bounce, not of a release.
    };

    void scheduleContacts(int32_t k, bool close) noexcept;
    void applyContact(const Contact& c) noexcept;
    void readSettings() noexcept;
    void rebuildGains() noexcept;

    const ParameterStore& params_;
    double fs_;
    int32_t organType_ = 0;  ///< 0 tonewheel, 1 transistor, 2 pipe.
    ToneGenerator generator_;
    ScannerVibrato vibrato_;
    RotarySpeaker rotary_;
    Random rng_{0x0D6A11ull};

    std::array<int32_t, kManualKeys> keyCount_{};  ///< Held 88-keys mapped onto each manual key.
    std::array<std::array<bool, kDrawbars>, kManualKeys> contact_{};
    std::array<bool, kNumKeys> held88_{};
    int32_t heldCount_ = 0;

    std::array<float, kDrawbars> barLevel_{};
    std::array<float, ToneGenerator::kWheels> target_{};    ///< Busbar gain per wheel.
    std::array<float, ToneGenerator::kWheels> gain_{};      ///< Smoothed (click-dependent).
    std::array<float, ToneGenerator::kWheels> percGain_{};  ///< Percussion busbar per wheel.
    std::array<float, ToneGenerator::kWheels> mixed_{};     ///< Per-sample combined gain.
    bool gainsDirty_ = true;

    std::array<Contact, 2048> contacts_{};
    int32_t contactCount_ = 0;
    int64_t now_ = 0;

    // Percussion.
    float percEnv_ = 0.0f;
    bool percArmed_ = true;   ///< Single trigger: re-armed only when all keys are up.
    // Click and leakage.
    float clickEnv_ = 0.0f;
    float clickLevel_ = 0.5f;
    Biquad clickFilter_;
    float leakLevel_ = 0.0f;
    float leakEnv_ = 0.0f;  ///< Leakage follows playing (slow release) instead of humming forever.

    // Preamp.
    OnePoleLowpass toneFilter_;
    float currentTone_ = -1.0f;
    float currentA4_ = 0.0f;  ///< The generator's tuning now, the wheel's bend included.
    BendGlide bend_;
    SmoothedValue drive_, expression_;
    AlignedBuffer mono_;
    int32_t silentBlocks_ = 1000;
};

}  // namespace hk

/**
 * @file Part.h
 * @brief One keyboard part: an independent sound with its own instruments and parameters.
 *
 * The four parts have stage-keyboard roles (see hk_part): Main and Coupled stack, Lower sits on a
 * split and Pedal plays the bass. A Part knows nothing about those roles; Engine routes keys to
 * it and mixes its output.
 *
 * Seamless changes
 * ----------------
 * Each instrument reads a private ParameterStore. The active instrument's copy follows the
 * part's store once per block; an instrument that has been switched away from stops following,
 * so it rings out with the settings it was playing with while the new sound takes over. Without
 * that, the tail would change character the moment the new preset was loaded, and an echo or
 * rotary tail would be cut.
 *
 * The rack serves every instrument except the electric piano, which keeps its rack inside its
 * own chain. Processing is skipped entirely while the rack is idle, so a part without effects
 * renders exactly as its instrument does.
 */
#pragma once

#include "dsp/Filters.h"

#include <array>
#include <cstdint>
#include <memory>

#include "core/ModelBuilder.h"
#include "core/Parameters.h"
#include "dsp/Simd.h"
#include "fx/EffectsRack.h"
#include "hk_engine.h"
#include "instruments/Instrument.h"

namespace hk {

class PianoInstrument;

/** Number of hk_instrument engines hosted by each part. */
inline constexpr int32_t kNumInstruments = HK_INSTRUMENT_COUNT;

struct LiveBuffer;

class Part {
public:
    /** Builds the acoustic model synchronously; never call from the audio thread. */
    explicit Part(double sampleRate);
    ~Part();

    Part(const Part&) = delete;
    Part& operator=(const Part&) = delete;

    /** The part's parameters: what the user edits. Any thread. */
    ParameterStore& params() noexcept { return params_; }
    const ParameterStore& params() const noexcept { return params_; }

    // ---- Audio thread --------------------------------------------------------------------
    /** Applies a pending instrument change and passes parameter changes to the active one. */
    void beginBlock() noexcept;
    void noteOn(int32_t key, float velocity) noexcept { active().noteOn(key, velocity); }
    void noteOff(int32_t key) noexcept { active().noteOff(key); }
    void setPedal(Pedal pedal, float value) noexcept;
    void setExpression(float value) noexcept;
    /** The pitch wheel, -1 (down) to 1 (up). The patch's Bend Range turns it into semitones. */
    void setPitchBend(float amount) noexcept;
    /** Releases every instrument of the part, including any still ringing out. */
    void allNotesOff() noexcept;
    /** Renders one block of kBlockSize stereo samples, overwriting the buffers. */
    void render(float* left, float* right) noexcept;
    /** Gives the part's Particles the sound of the other parts. Before audio runs. */
    void setLiveBuffer(const LiveBuffer* buffer) noexcept;
    /** Sets the shared tempo for what follows it. Audio thread. */
    void setTempo(float bpm) noexcept;
    /** True when nothing is sounding, so a disabled part need not be rendered. */
    bool isSilent() const noexcept;
    /** Fades out the quietest of the active instrument's voices. See Instrument::shedVoices. */
    int32_t shedVoices(int32_t count) noexcept { return active().shedVoices(count); }

    int32_t activeVoices() const noexcept;
    float keyLevel(int32_t key) const noexcept;
    int32_t activeInstrument() const noexcept { return active_; }

    // ---- Offline / monitoring ---------------------------------------------------------------
    /** Offline only: rebuilds the acoustic model from the part's parameters and installs it. */
    void rebuildNow();
    const ModelSet& models() const noexcept;
    uint32_t modelGeneration() const noexcept;
    bool rebuilding() const noexcept { return builder_->rebuilding(); }

private:
    Instrument& active() noexcept { return *instruments_[static_cast<size_t>(active_)]; }
    void selectInstrument() noexcept;
    bool isRendering(size_t instrument) const noexcept {
        return static_cast<int32_t>(instrument) == active_ || ringing_[instrument];
    }

    ParameterStore params_;
    std::array<ParameterStore, kNumInstruments> instrumentParams_;
    std::unique_ptr<ModelBuilder> builder_;
    PianoInstrument* piano_ = nullptr;  ///< Also stored in instruments_.
    std::array<std::unique_ptr<Instrument>, kNumInstruments> instruments_{};
    EffectsRack rack_;

    int32_t active_ = 0;
    std::array<bool, kNumInstruments> ringing_{};  ///< Switched away from and still sounding.
    uint32_t syncedGeneration_ = 0;
    double fs_;
    float tempo_ = 120.0f;
    Biquad eqLowL_, eqLowR_, eqMidL_, eqMidR_, eqHighL_, eqHighR_;
    float eqLow_ = 0.0f, eqMid_ = 0.0f, eqHigh_ = 0.0f;
    bool eqActive_ = false;
    std::array<float, 3> pedals_{};
    float expression_ = 1.0f;
    float bend_ = 0.0f;          ///< The wheel, -1..1.
    float bendSent_ = 0.0f;      ///< Semitones last given to the active instrument.
    AlignedBuffer scratchL_, scratchR_, rackL_, rackR_;
};

}  // namespace hk

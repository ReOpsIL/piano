/**
 * @file PianoInstrument.h
 * @brief The physical-model acoustic keyboard: grand, upright, fortepiano and harpsichord.
 *
 * Signal flow per block:
 *
 *   hammer / plectrum pulse ──► StringVoice per key (coupled-unison modal strings)
 *                                   │ bridge force (panned)
 *   MechanicalNoise ───────────────┤
 *   SympatheticBank (open strings) ◄┤──► back into the bridge bus
 *                                   ▼
 *                     soundboard convolution (stereo IR) ──► body/direct mix
 *                     CaseBody (rim, key-bed, air) ────────────► added around the board
 *
 * Heavy model objects (key models, soundboard IRs) are built by the shared
 * ModelBuilder on its worker thread and swapped in at block boundaries.
 */
#pragma once

#include <array>
#include <cstdint>
#include <memory>

#include "core/ModelBuilder.h"
#include "core/Parameters.h"
#include "dsp/PartitionedConvolver.h"
#include "dsp/Simd.h"
#include "fx/CaseBody.h"
#include "fx/Microphone.h"
#include "fx/MechanicalNoise.h"
#include "instruments/Instrument.h"
#include "model/Hammer.h"
#include "voice/StringVoice.h"
#include "voice/SympatheticBank.h"

namespace hk {

class PianoInstrument final : public Instrument {
public:
    /** Takes ownership of the initial model and soundboard. */
    PianoInstrument(const ParameterStore& params, ModelBuilder& builder, std::unique_ptr<ModelSet> models,
                    std::unique_ptr<SoundboardResponse> soundboard, double sampleRate);
    ~PianoInstrument() override;

    void noteOn(int32_t key, float velocity) noexcept override;
    void noteOff(int32_t key) noexcept override;
    void setPedal(Pedal pedal, float value) noexcept override;
    void allNotesOff() noexcept override;
    void render(float* left, float* right) noexcept override;
    int32_t shedVoices(int32_t count) noexcept override;
    bool isSilent() const noexcept override;
    int32_t activeVoices() const noexcept override { return activeVoices_; }
    float keyLevel(int32_t key) const noexcept override;

    /** Offline only: installs freshly built objects immediately (no audio thread running). */
    void install(std::unique_ptr<ModelSet> models, std::unique_ptr<SoundboardResponse> soundboard);

    const ModelSet& models() const noexcept { return *models_; }

private:
    void swapInNewModels() noexcept;
    void updateDampers() noexcept;
    void enforcePolyphony() noexcept;
    void renderStrings() noexcept;
    /** Felt stiffness relative to the default, from the Hardness control. */
    double hammerStiffnessScale() const noexcept;
    void computeStrike(const KeyModel& model, float velocity, float unaCorda) noexcept;

    const ParameterStore& params_;
    ModelBuilder& builder_;
    double fs_;

    ModelSet* models_ = nullptr;                ///< Owned; retired through the builder.
    SoundboardResponse* soundboard_ = nullptr;  ///< Owned; retired through the builder.
    HammerSimulator hammer_;
    ForcePulse pulse_{};
    std::array<StringVoice, kNumKeys> voices_{};
    SympatheticBank sympathetic_;
    MechanicalNoise noise_;
    CaseBody case_;
    Microphone mic_;
    PartitionedConvolver boardL_, boardR_;

    std::array<bool, kNumKeys> keyHeld_{};
    std::array<bool, kNumKeys> sostenutoLatched_{};
    std::array<float, kNumKeys> damperTarget_{};
    std::array<float, kNumKeys> damperEngagement_{};
    std::array<bool, kNumKeys> voiceActive_{};
    float sustainTarget_ = 0.0f, sustain_ = 0.0f;
    float sostenuto_ = 0.0f, soft_ = 0.0f;
    bool sustainDown_ = false;
    int32_t activeVoices_ = 0;
    int32_t quietBlocks_ = 0;

    AlignedBuffer voiceBuf_, busL_, busR_, bridge_, drive_, boardOutL_, boardOutR_;
    AlignedBuffer caseL_, caseR_, caseDrive_;  ///< Rim and key-bed radiation, around the soundboard.
    /// Two-way coupling state: last block's bridge signal and each key's own share of it.
    AlignedBuffer bridgePrev_, voicePrev_, voiceDrive_;
    AlignedBuffer physicalPrev_, physicalNow_;  ///< Bridge force in physical units (trims removed).
    std::array<bool, kNumKeys> hadPrev_{};
};

}  // namespace hk

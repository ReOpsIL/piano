/**
 * @file Parameters.h
 * @brief Static parameter table and the lock-free runtime parameter store.
 *
 * The table below is the single source of truth for every user-facing
 * parameter: its id, display metadata, range and how the engine reacts to a
 * change. The C API (`hk_param_*`), the factory presets and the SwiftUI front
 * end are all driven from it — add a parameter here and it shows up in the UI.
 */
#pragma once

#include <array>
#include <atomic>
#include <cstdint>

#include "model/KeyVoicing.h"

namespace hk {

/** Stable parameter indices. The order defines the C API indices. */
enum class ParamId : int32_t {
    // Hammer
    HammerHardness,
    HammerHardening,
    HammerMass,
    StrikePoint,
    VelocityCurve,
    // Strings
    Inharmonicity,
    UnisonDetune,
    BridgeCoupling,
    Sustain,
    StringHfDamping,
    // Soundboard
    SoundboardResonance,
    SoundboardBrightness,
    SoundboardBody,
    Sympathetic,
    // Action
    DamperStrength,
    DamperTime,
    MechanicalNoise,
    HammerKnock,
    // Tuning
    TuningA4,
    Stretch,
    // Room
    ReverbMix,
    ReverbSize,
    ReverbDecay,
    ReverbDamping,
    ReverbPredelay,
    // Output
    StereoWidth,
    Tone,
    Volume,
    Polyphony,

    // ---- Appended in 1.1 (instrument library) ----
    Instrument,
    // Acoustic additions
    PianoSize,
    Excitation,
    OctaveChoir,
    // Electric piano
    EpType,
    EpHardness,
    EpBell,
    EpDecay,
    EpTonebar,
    EpDamper,
    EpPickupSymmetry,
    EpPickupProximity,
    EpDrive,
    EpBass,
    EpTreble,
    EpTremoloDepth,
    EpTremoloRate,
    EpTremoloStereo,
    // Tonewheel organ
    Drawbar16,
    Drawbar513,
    Drawbar8,
    Drawbar4,
    Drawbar223,
    Drawbar2,
    Drawbar135,
    Drawbar113,
    Drawbar1,
    PercOn,
    PercHarmonic,
    PercDecay,
    PercVolume,
    VibratoMode,
    KeyClick,
    Leakage,
    OrganDrive,
    OrganTone,
    RotarySpeed,
    RotaryMix,
    RotaryBalance,
    RotaryMicDistance,
    // Acoustic: string non-linearity (1.2)
    Phantom,
    // Effects rack (1.2; every instrument since 1.4)
    FxPhaser,
    FxPhaserRate,
    FxChorus,
    FxChorusRate,
    FxDelay,
    FxDelayTime,
    FxDelayFeedback,
    FxRotary,
    // Acoustic: noise switches (1.3)
    PedalNoise,
    HammerNoise,
    // Master EQ (1.4)
    EqLow,
    EqMid,
    EqHigh,
    // Temperaments (1.4)
    Temperament,
    TemperamentKey,
    // Acoustic: advanced model values (1.4)
    SingleStringsTop,
    DoubleStringsTop,
    Polarization,
    BridgeReactance,
    AdmittanceSpread,
    HammerImbalance,
    BoardOnset,
    // Synthesizer (1.4)
    SynthWave1,
    SynthWave2,
    SynthOsc2Mix,
    SynthOsc2Semitones,
    SynthDetune,
    SynthSub,
    SynthNoise,
    SynthUnison,
    SynthSpread,
    SynthCutoff,
    SynthResonance,
    SynthFilterEnv,
    SynthKeyTrack,
    SynthVelocity,
    SynthFilterAttack,
    SynthFilterDecay,
    SynthFilterSustain,
    SynthFilterRelease,
    SynthAttack,
    SynthDecay,
    SynthSustain,
    SynthRelease,
    SynthLfoRate,
    SynthVibrato,
    SynthLfoFilter,
    SynthTremolo,
    // Ambience (1.4)
    AmbienceScene,
    AmbienceLevel,
    AmbienceTone,
    AmbienceMotion,
    // Particles (1.4)
    ParticleSource,
    ParticleDensity,
    ParticleSize,
    ParticleSpread,
    ParticleShimmer,
    ParticleScatter,
    ParticleBloom,
    ParticleFade,
    // Organ types and the aliquot string (1.4)
    OrganType,
    Aliquot,
    // Ambience: second scene and surroundings (1.5)
    AmbienceScene2,
    AmbienceBlend,
    AmbienceDistance,
    AmbienceWidth,
    AmbienceDuck,
    AmbienceEvolve,
    // Scale, soundboard and case (1.6)
    StringLength,
    BoardSize,
    CaseSize,
    BoardPower,
    BoardFullness,
    CaseLevel,
    CaseRing,
    CaseWood,
    // Synthesizer voice features (classic polysynth concepts)
    SynthPulseWidth,
    SynthSync,
    SynthFilterType,
    SynthDrive,
    SynthPolyEnv,
    SynthPolyOsc,
    SynthPolyDest,
    SynthVoiceMode,
    SynthGlide,
    SynthVintage,
    SynthPanSpread,
    SynthLfoShape,
    SynthLfoDelay,
    SynthLfoPulse,
    // Tempo and the playing tools
    Tempo,
    ArpOn,
    ArpMode,
    ArpRate,
    ArpOctaves,
    ArpGate,
    ArpHold,
    StrumTime,
    ChordFollow,
    FxDelaySync,
    SynthLfoSync,
    // Mallets and plucked strings
    ModalType,
    ModalHardness,
    ModalPosition,
    ModalDecay,
    ModalDamping,
    ModalBody,
    ModalNoise,
    ModalTremolo,
    ModalTremoloRate,
    // Particles from live sound
    ParticleFreeze,
    ParticleRegion,
    // Room, master and microphones
    ReverbType,
    PartReverbSend,
    PartEqLow,
    PartEqMid,
    PartEqHigh,
    MasterCompressor,
    MasterTape,
    MicDistance,
    MicAngle,
    AmbienceDetail,
    AmbienceKey,
    AmbienceLowCut,
    AmbienceDrift,
    AmbienceSwell,
    AmbienceSwellTime,
    AmbienceFollow,
    GuitarType,
    GuitarPosition,
    GuitarTouch,
    GuitarDecay,
    GuitarBody,
    GuitarResonance,
    GuitarNoise,
    GuitarMic,
    GuitarBassTone,
    GuitarBassRing,
    GuitarKnock,
    GuitarAir,
    GuitarStretch,
    GuitarStop,

    // Drums
    DrumKit,
    DrumTune,
    DrumRing,
    DrumWires,
    DrumHardness,
    DrumKickLevel,
    DrumSnareLevel,
    DrumCymbalLevel,
    DrumWidth,

    GuitarDrive,

    BendRange,

    // Calibration of the acoustic piano: the model's own constants, shown in the voicing panel.
    FeltDamping,
    SoftestBlow,
    HardestBlow,
    WaveReturn,
    TrebleVoicing,
    KeyTrims,
    StringTension,
    SidewaysCoupling,
    SidewaysDetune,
    PhantomSpread,
    DamperCorner,
    BridgeRolloff,
    BassRelief,
    BoardLowestMode,
    BoardModeSpacing,
    BoardRadiation,
    BoardHighRolloff,
    BoardDampingCorner,
    BoardLowSpread,
    FrameShake,

    Count
};

inline constexpr int32_t kParamCount = static_cast<int32_t>(ParamId::Count);

/** What has to be recomputed when a parameter changes (bit flags; Live = none). */
enum class ParamScope : uint8_t {
    Live = 0,        ///< Read by the audio thread every block (or at note-on). Instant.
    KeyModel = 1,    ///< Requires rebuilding the per-key string/hammer model (worker thread).
    Soundboard = 2,  ///< Requires regenerating the soundboard impulse response (worker thread).
    KeyModelAndSoundboard = 3
};

/** Instrument bit masks (1 << hk_instrument). */
inline constexpr uint32_t kMaskAcoustic = 1u << 0;
inline constexpr uint32_t kMaskElectric = 1u << 1;
inline constexpr uint32_t kMaskOrgan = 1u << 2;
inline constexpr uint32_t kMaskSynth = 1u << 3;
inline constexpr uint32_t kMaskParticles = 1u << 4;
inline constexpr uint32_t kMaskModal = 1u << 5;
inline constexpr uint32_t kMaskGuitar = 1u << 6;
inline constexpr uint32_t kMaskDrums = 1u << 7;
inline constexpr uint32_t kMaskAll = kMaskDrums | kMaskGuitar | kMaskAcoustic | kMaskElectric | kMaskOrgan | kMaskSynth | kMaskParticles | kMaskModal;

/** Display group (mirrors hk_group_info). */
struct GroupSpec {
    const char* name;
    uint32_t instruments;
};

/** Static description of a parameter (mirrors hk_param_info + scope). */
struct ParamSpec {
    const char* id;
    const char* name;
    const char* group;
    const char* unit;
    const char* description;
    float minValue;
    float maxValue;
    float defaultValue;
    uint32_t flags;   ///< hk_param_flags bits.
    ParamScope scope;
    uint32_t instruments = kMaskAll;  ///< Instruments the parameter applies to.
    const char* choices = nullptr;    ///< '|'-separated labels for choice parameters.
};

/** Number of display groups. */
inline constexpr size_t kNumGroups = 41;

/** Display groups in recommended order. */
const std::array<GroupSpec, kNumGroups>& groupTable() noexcept;

/** Returns the spec of a parameter. */
const ParamSpec& paramSpec(ParamId id) noexcept;

/** Returns the full table (index == ParamId value). */
const std::array<ParamSpec, kParamCount>& paramTable() noexcept;

/** Looks up a parameter by its string id; returns -1 when unknown. */
int32_t findParam(const char* id) noexcept;

/**
 * Lock-free parameter storage shared between control threads and the audio
 * thread. Each value is an independent relaxed atomic float; additionally a
 * generation counter per rebuild scope lets the model builder detect changes
 * without polling every value.
 */
class ParameterStore {
public:
    ParameterStore() noexcept { resetToDefaults(); }

    /** Sets a value (clamped, integer-quantised if needed) and bumps the scope generation. */
    void set(ParamId id, float value) noexcept;

    /** Reads a value (relaxed; safe from any thread). */
    float get(ParamId id) const noexcept {
        return values_[static_cast<size_t>(id)].load(std::memory_order_relaxed);
    }

    /**
     * Copies every value that differs from `other`, bumping generations only for real changes.
     * Allocation-free and bounded, so the audio thread may use it.
     */
    void copyChangedFrom(const ParameterStore& other) noexcept;

    /** Restores every parameter to its default value. */
    void resetToDefaults() noexcept;

    /** Monotonic counter incremented whenever a parameter affecting `scope` changes. */
    uint32_t generation(ParamScope scope) const noexcept {
        return generations_[scopeSlot(scope)].load(std::memory_order_acquire);
    }

    /** Monotonic counter incremented whenever *any* parameter changes. */
    uint32_t anyGeneration() const noexcept { return anyGeneration_.load(std::memory_order_acquire); }

    /**
     * Sets the amounts (-1 ... 1, clamped) of one voicing quantity for keys 0 ... count-1 (A0 up),
     * and rebuilds the key models if any changed. Control thread.
     */
    void setVoicing(VoicingId id, const float* amounts, int32_t count) noexcept;

    /** The voicing amount of one quantity at one key (relaxed; safe from any thread). */
    float voicing(VoicingId id, int32_t key) const noexcept {
        return voicing_[voicingSlot(id, key)].load(std::memory_order_relaxed);
    }

    /** Snapshot of the whole voicing, for a model build. */
    KeyVoicing voicingSnapshot() const noexcept;

private:
    static size_t voicingSlot(VoicingId id, int32_t key) noexcept {
        return static_cast<size_t>(id) * kVoicingKeys + static_cast<size_t>(key);
    }
    void bumpVoicing() noexcept;

    static size_t scopeSlot(ParamScope s) noexcept {
        return s == ParamScope::KeyModel ? 1 : (s == ParamScope::Soundboard ? 2 : 0);
    }

    std::array<std::atomic<float>, kParamCount> values_{};
    std::array<std::atomic<uint32_t>, 3> generations_{};  ///< [live, key model, soundboard]
    std::atomic<uint32_t> anyGeneration_{0};
    std::array<std::atomic<float>, static_cast<size_t>(kVoicingCount) * kVoicingKeys> voicing_{};
    /// Identifies the voicing's contents: 0 is all neutral, and every change takes a stamp no store
    /// has used, so two stores with the same stamp hold the same voicing and a copy can skip it.
    std::atomic<uint64_t> voicingStamp_{0};
};

}  // namespace hk

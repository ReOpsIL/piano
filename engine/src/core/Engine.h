/**
 * @file Engine.h
 * @brief Top-level piano engine: owns every component and runs the signal flow.
 *
 * Signal flow per 64-sample block
 * -------------------------------
 *
 *   events ──► key/pedal state ──► hammer pulses ──► StringVoice (one per key, modal strings)
 *                                                        │ bridge force (panned)
 *   MechanicalNoise (knocks, dampers, pedal) ────────────┤
 *   SympatheticBank (open strings, driven by bridge) ◄───┤──► added back to the bridge bus
 *                                                        ▼
 *                                         Soundboard convolution (stereo IR)
 *                                                        ▼
 *                                         body/direct mix ──► Reverb (FDN) ──► OutputStage
 *
 * Threads: render() runs on the audio thread; note/pedal/parameter calls may
 * come from any thread (events go through a lock-free queue, parameters are
 * atomics). Model rebuilds run on the ModelBuilder worker.
 *
 * The host may request any number of frames: the engine renders fixed
 * internal blocks of kBlockSize into a small FIFO, so with power-of-two host
 * buffers there is no added latency.
 */
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>

#include "core/LockFreeQueue.h"
#include "core/MidiParser.h"
#include "core/ModelBuilder.h"
#include "core/Parameters.h"
#include "dsp/PartitionedConvolver.h"
#include "dsp/Simd.h"
#include "fx/MechanicalNoise.h"
#include "fx/OutputStage.h"
#include "fx/Reverb.h"
#include "model/Hammer.h"
#include "voice/StringVoice.h"
#include "voice/SympatheticBank.h"

namespace hk {

inline constexpr int32_t kNumKeys = 88;
inline constexpr int32_t kBlockSize = 64;
inline constexpr int32_t kScopeCapacity = 8192;

enum class Pedal : uint8_t { Sustain = 0, Sostenuto = 1, Soft = 2 };

/** Monitoring snapshot (mirrors hk_status). */
struct EngineStatus {
    int32_t activeVoices = 0;
    float cpuLoad = 0.0f;
    float peakLeft = 0.0f, peakRight = 0.0f;
    float sustain = 0.0f, sostenuto = 0.0f, soft = 0.0f;
    uint32_t modelGeneration = 0;
    bool rebuilding = false;
    double sampleRate = 48000.0;
};

class Engine final : private MidiHandler {
public:
    /** Builds the initial model synchronously and starts the worker thread. */
    Engine(double sampleRate, int32_t maxBlockFrames);
    ~Engine() override;

    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // ---- Audio thread --------------------------------------------------------------------
    /** Renders `frames` stereo samples (overwrites the buffers). Real-time safe. */
    void render(float* left, float* right, int32_t frames) noexcept;

    // ---- Any thread ----------------------------------------------------------------------
    void noteOn(int32_t midi, float velocity) noexcept;
    void noteOff(int32_t midi) noexcept;
    void setPedal(Pedal pedal, float value) noexcept;
    void sendMidi(const uint8_t* bytes, int32_t length) noexcept;
    void allNotesOff() noexcept;

    /**
     * Offline use only (renderer, tests): rebuilds the model and soundboard from the
     * current parameters on the calling thread and installs them immediately.
     * Must not be called while another thread is inside render().
     */
    void rebuildNow();

    /** Model currently used by the audio thread (offline inspection only). */
    const ModelSet& currentModels() const noexcept { return *models_; }

    ParameterStore& params() noexcept { return params_; }
    const ParameterStore& params() const noexcept { return params_; }

    EngineStatus status() const noexcept;
    int32_t keyStates(float* levels, uint8_t* held, int32_t count) const noexcept;
    int32_t readScope(float* out, int32_t count) const noexcept;
    double sampleRate() const noexcept { return fs_; }

private:
    // MidiHandler (called from the thread that calls sendMidi).
    void onNoteOn(int32_t note, float velocity) override { noteOn(note, velocity); }
    void onNoteOff(int32_t note) override { noteOff(note); }
    void onController(int32_t controller, float value) override;

    void pushEvent(const PerformanceEvent& e) noexcept;

    /** Renders one internal block into blockL_/blockR_. */
    void renderBlock() noexcept;
    void swapInNewModels() noexcept;
    void processEvents() noexcept;
    void handleNoteOn(int32_t key, float velocity) noexcept;
    void handleNoteOff(int32_t key) noexcept;
    void handlePedal(Pedal pedal, float value) noexcept;
    void handleAllNotesOff() noexcept;
    void updateDampers() noexcept;
    void enforcePolyphony() noexcept;
    void renderStrings() noexcept;
    void mixAndFinish() noexcept;
    void publishMonitoring(float renderSeconds, int32_t frames) noexcept;

    // ---- Configuration -------------------------------------------------------------------
    double fs_;
    ParameterStore params_;
    std::unique_ptr<ModelBuilder> builder_;

    // ---- Audio-thread state ----------------------------------------------------------------
    ModelSet* models_ = nullptr;               ///< Owned; retired through the builder.
    SoundboardResponse* soundboard_ = nullptr; ///< Owned; retired through the builder.
    HammerSimulator hammer_;
    ForcePulse pulse_{};
    std::array<StringVoice, kNumKeys> voices_{};
    SympatheticBank sympathetic_;
    MechanicalNoise noise_;
    PartitionedConvolver boardL_, boardR_;
    Reverb reverb_;
    OutputStage output_;

    std::array<bool, kNumKeys> keyHeld_{};
    std::array<bool, kNumKeys> sostenutoLatched_{};
    std::array<float, kNumKeys> damperTarget_{};
    std::array<float, kNumKeys> damperEngagement_{};
    std::array<bool, kNumKeys> voiceActive_{};
    float sustainTarget_ = 0.0f, sustain_ = 0.0f;
    float sostenuto_ = 0.0f, soft_ = 0.0f;
    bool sustainDown_ = false;

    // Block buffers.
    AlignedBuffer voiceBuf_, busL_, busR_, bridge_, drive_, boardOutL_, boardOutR_, wetL_, wetR_;
    AlignedBuffer blockL_, blockR_;
    int32_t fifoPos_ = kBlockSize;  ///< Read position in blockL_/blockR_ (== kBlockSize: empty).

    // ---- Cross-thread ------------------------------------------------------------------------
    MpmcQueue<PerformanceEvent, 2048> events_;

    std::atomic<int32_t> statActiveVoices_{0};
    std::atomic<float> statCpu_{0.0f};
    std::atomic<float> statPeakL_{0.0f}, statPeakR_{0.0f};
    std::atomic<float> statSustain_{0.0f}, statSostenuto_{0.0f}, statSoft_{0.0f};
    std::atomic<uint32_t> statGeneration_{0};
    std::array<std::atomic<float>, kNumKeys> statKeyLevel_{};
    std::array<std::atomic<uint8_t>, kNumKeys> statKeyHeld_{};
    std::array<float, kScopeCapacity> scope_{};
    std::atomic<uint32_t> scopeWrite_{0};
    float peakL_ = 0.0f, peakR_ = 0.0f, cpuSmoothed_ = 0.0f;
};

}  // namespace hk

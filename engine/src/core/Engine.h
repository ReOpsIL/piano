/**
 * @file Engine.h
 * @brief Top-level engine: hosts the instruments, the room and the output stage.
 *
 * Signal flow per 64-sample block
 * -------------------------------
 *
 *   events ──► active Instrument (acoustic piano | electric piano | tonewheel organ)
 *                    │ (the previous instrument keeps rendering its release tail after a switch)
 *                    ▼
 *              Reverb (FDN room) ──► OutputStage (tone, width, volume, limiter) ──► host
 *
 * Threads: render() runs on the audio thread; note/pedal/parameter calls may
 * come from any thread (events go through a lock-free queue, parameters are
 * atomics). Acoustic-model rebuilds run on the ModelBuilder worker.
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
#include "dsp/Simd.h"
#include "fx/OutputStage.h"
#include "fx/Reverb.h"
#include "instruments/Instrument.h"

namespace hk {

class PianoInstrument;

inline constexpr int32_t kScopeCapacity = 8192;
inline constexpr int32_t kNumInstruments = 3;

/** Monitoring snapshot (mirrors hk_status). */
struct EngineStatus {
    int32_t activeVoices = 0;
    float cpuLoad = 0.0f;
    float peakLeft = 0.0f, peakRight = 0.0f;
    float sustain = 0.0f, sostenuto = 0.0f, soft = 0.0f;
    uint32_t modelGeneration = 0;
    bool rebuilding = false;
    double sampleRate = 48000.0;
    int32_t instrument = 0;
    uint32_t paramGeneration = 0;
    int32_t presetIndex = -1;
};

class Engine final : private MidiHandler {
public:
    /** Builds the initial acoustic model synchronously and starts the worker thread. */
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

    /** Applies factory preset `index` (any thread). Returns false if out of range. */
    bool applyPreset(int32_t index) noexcept;

    /** Resets every parameter to its default; the active factory preset becomes "none" (-1). */
    void resetParams() noexcept {
        params_.resetToDefaults();
        presetIndex_.store(-1, std::memory_order_relaxed);
    }

    /**
     * Offline use only (renderer, tests): rebuilds the acoustic model and soundboard from the
     * current parameters on the calling thread and installs them immediately.
     * Must not be called while another thread is inside render().
     */
    void rebuildNow();

    /** Acoustic model currently used by the audio thread (offline inspection only). */
    const ModelSet& currentModels() const noexcept;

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
    void onProgramChange(int32_t program) override { applyPreset(program); }

    void pushEvent(const PerformanceEvent& e) noexcept;
    void renderBlock() noexcept;
    void processEvents() noexcept;
    void selectInstrument() noexcept;
    void finishBlock() noexcept;
    void publishMonitoring(float renderSeconds, int32_t frames) noexcept;

    // ---- Configuration -------------------------------------------------------------------
    double fs_;
    ParameterStore params_;
    std::unique_ptr<ModelBuilder> builder_;

    // ---- Audio-thread state ----------------------------------------------------------------
    PianoInstrument* piano_ = nullptr;  ///< Also stored in instruments_[0].
    std::array<std::unique_ptr<Instrument>, kNumInstruments> instruments_{};
    int32_t active_ = 0;
    int32_t releasing_ = -1;  ///< Previous instrument still rendering its tail, or -1.
    std::array<float, 3> pedals_{};
    float expressionApplied_ = 1.0f;
    std::array<bool, kNumKeys> keyHeld_{};
    Reverb reverb_;
    OutputStage output_;
    AlignedBuffer tailL_, tailR_, wetL_, wetR_, blockL_, blockR_;
    int32_t fifoPos_ = kBlockSize;  ///< Read position in blockL_/blockR_ (== kBlockSize: empty).

    // ---- Cross-thread ------------------------------------------------------------------------
    MpmcQueue<PerformanceEvent, 2048> events_;
    std::atomic<int32_t> presetIndex_{-1};
    std::atomic<float> expression_{1.0f};  ///< CC11 swell pedal, 0..1.

    std::atomic<int32_t> statActiveVoices_{0};
    std::atomic<float> statCpu_{0.0f};
    std::atomic<float> statPeakL_{0.0f}, statPeakR_{0.0f};
    std::atomic<float> statSustain_{0.0f}, statSostenuto_{0.0f}, statSoft_{0.0f};
    std::atomic<uint32_t> statGeneration_{0};
    std::atomic<int32_t> statInstrument_{0};
    std::array<std::atomic<float>, kNumKeys> statKeyLevel_{};
    std::array<std::atomic<uint8_t>, kNumKeys> statKeyHeld_{};
    std::array<float, kScopeCapacity> scope_{};
    std::atomic<uint32_t> scopeWrite_{0};
    float peakL_ = 0.0f, peakR_ = 0.0f, cpuSmoothed_ = 0.0f;
};

}  // namespace hk

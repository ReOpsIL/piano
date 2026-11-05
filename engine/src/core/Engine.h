/**
 * @file Engine.h
 * @brief Top-level engine: routes the keyboard to four parts, then room and output stage.
 *
 * Signal flow per 64-sample block
 * -------------------------------
 *
 *   events ──► key routing ──► Main ──────┐
 *                          ├─► Lower ─────┤ level, pan, Morph
 *                          ├─► Coupled ───┤ (each Part: instruments + effects rack)
 *                          └─► Pedal ─────┘
 *                                         ▼
 *              Reverb (FDN room) ──► OutputStage (tone, width, volume, limiter) ──► host
 *
 * Main always plays. With no other part enabled and Main at unity, its output passes through
 * untouched, so a one-part patch sounds exactly as it did before parts existed.
 *
 * Threads: render() runs on the audio thread; note/pedal/parameter calls may come from any thread
 * (events go through a lock-free queue, parameters are atomics). Parts are built on the control
 * thread the first time they are needed, because a Part builds a full acoustic model, and are
 * published through an atomic pointer. They then live until the engine is destroyed, so the audio
 * thread never allocates or frees one. Acoustic-model rebuilds run on each part's ModelBuilder.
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
#include <mutex>

#include "core/Capture.h"
#include "core/LockFreeQueue.h"
#include "core/MidiFile.h"
#include "core/MidiParser.h"
#include "core/ObjectExchange.h"
#include "core/ModelBuilder.h"
#include "core/Parameters.h"
#include "core/Part.h"
#include "dsp/Simd.h"
#include "fx/Ambience.h"
#include "fx/OutputStage.h"
#include "fx/Reverb.h"
#include "instruments/Instrument.h"

namespace hk {

inline constexpr int32_t kScopeCapacity = 8192;
/** Number of keyboard parts (hk_part). */
inline constexpr int32_t kNumParts = 4;
/** Default Morph position: Main and Coupled both at full level. */
inline constexpr float kMorphBoth = 0.5f;

/** How a part is played (mirrors hk_part_settings). */
struct PartSettings {
    bool enabled = false;
    float levelDb = 0.0f;
    float pan = 0.0f;
    int32_t transpose = 0;
    int32_t keyLow = 21, keyHigh = 108;
    int32_t velocityLow = 1, velocityHigh = 127;
    bool receivePedals = true;
    bool lowNotePriority = false;
};

/** Monitoring snapshot of one part (mirrors hk_part_status). */
struct PartStatus {
    int32_t activeVoices = 0;
    int32_t instrument = 0;
    int32_t presetIndex = -1;
    bool rebuilding = false;
};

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

    /**
     * Applies factory preset `index` as a whole patch (any thread except audio). A layered preset
     * builds the parts it needs. Returns false if out of range.
     */
    bool applyPreset(int32_t index);

    /** Resets Main to its defaults and disables the other parts. */
    void resetParams() noexcept;

    /**
     * Changes how `part` is played. Building a part for the first time takes a few tens of
     * milliseconds, so call this from a thread that can wait (never the audio thread).
     */
    bool setPart(int32_t part, const PartSettings& settings);
    PartSettings partSettings(int32_t part) const noexcept;
    PartStatus partStatus(int32_t part) const noexcept;

    /** Parameters of `part`, building it if needed; nullptr if out of range. */
    ParameterStore* partParams(int32_t part);
    /** Reads a parameter of `part`, without building it (defaults if not built yet). */
    float partParam(int32_t part, ParamId id) const noexcept;
    /** Applies factory preset `index` to one part, leaving the other parts alone. */
    bool applyPartPreset(int32_t part, int32_t index);

    /** Sets the Main/Coupled balance: 0 Main only, 0.5 both, 1 Coupled only (MIDI CC 16). */
    void setMorph(float value) noexcept;
    float morph() const noexcept { return morph_.load(std::memory_order_relaxed); }

    /**
     * Offline use only (renderer, tests): rebuilds the acoustic model and soundboard from the
     * current parameters on the calling thread and installs them immediately.
     * Must not be called while another thread is inside render().
     */
    void rebuildNow();

    /** Acoustic model currently used by the audio thread (offline inspection only). */
    const ModelSet& currentModels() const noexcept;

    /** Parameters of Main, which also hold the shared Room and Output settings. */
    ParameterStore& params() noexcept { return main_->params(); }
    const ParameterStore& params() const noexcept { return main_->params(); }

    // ---- Recording and playback (any thread except audio) --------------------------------
    /** Starts recording the output and the performance. Allocates on first use. */
    void startCapture() { capture_.start(); }
    void stopCapture() noexcept { capture_.stop(); }
    Capture& capture() noexcept { return capture_; }
    const Capture& capture() const noexcept { return capture_; }

    /** Loads a Standard MIDI File for playback. Returns false if it cannot be read. */
    bool loadSequence(const uint8_t* bytes, size_t length);
    /** Plays the loaded sequence from the start, through the same path as live playing. */
    void startPlayback() noexcept { playerCommand_.store(kPlayerPlay, std::memory_order_release); }
    /** Stops playback and releases everything it was holding. */
    void stopPlayback() noexcept { playerCommand_.store(kPlayerStop, std::memory_order_release); }
    bool isPlaying() const noexcept { return statPlaying_.load(std::memory_order_relaxed); }
    double playbackSeconds() const noexcept {
        return static_cast<double>(statPlayerFrame_.load(std::memory_order_relaxed)) / fs_;
    }
    double sequenceSeconds() const noexcept {
        return static_cast<double>(sequenceFrames_.load(std::memory_order_relaxed)) / fs_;
    }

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

    static constexpr int32_t kPlayerNone = 0, kPlayerPlay = 1, kPlayerStop = 2;

    /** Everything the audio thread keeps for one part. */
    struct PartRoute {
        Part* part = nullptr;
        bool live = false;                       ///< Enabled and receiving notes.
        bool ringing = false;                    ///< Disabled, with a tail still sounding.
        std::array<int8_t, kNumKeys> sounding{}; ///< Played key -> sounding key, or -1.
        std::array<float, kNumKeys> lowHeld{};   ///< Low-note priority: velocity of held keys.
        int32_t lowKey = -1;                     ///< Low-note priority: the key now playing.
        float gainL = 1.0f, gainR = 1.0f;
    };
    /** Settings shared with the control thread, one atomic per field. */
    struct PartControl {
        std::atomic<bool> enabled{false}, receivePedals{true}, lowNotePriority{false};
        std::atomic<float> levelDb{0.0f}, pan{0.0f};
        std::atomic<int32_t> transpose{0}, keyLow{21}, keyHigh{108}, velocityLow{1}, velocityHigh{127};
        std::atomic<int32_t> presetIndex{-1};
    };

    void pushEvent(const PerformanceEvent& e) noexcept;
    void renderBlock() noexcept;
    void updateParts() noexcept;
    void processEvents() noexcept;
    void dispatch(const PerformanceEvent& e) noexcept;
    void updatePlayer() noexcept;
    void stopPlayer() noexcept;
    void routeNoteOn(size_t part, int32_t key, float velocity) noexcept;
    void routeNoteOff(size_t part, int32_t key) noexcept;
    void startKey(PartRoute& route, const PartControl& control, int32_t key, float velocity) noexcept;
    void stopKey(PartRoute& route, int32_t key) noexcept;
    void refreshLowNote(PartRoute& route, const PartControl& control) noexcept;
    void clearRoute(PartRoute& route) noexcept;
    void mixParts() noexcept;
    void finishBlock() noexcept;
    void publishMonitoring(float renderSeconds, int32_t frames) noexcept;

    /** Returns `part`, building and publishing it if needed. Control thread only. */
    Part& ensurePart(int32_t part);
    /** Restores the role defaults: Lower below middle C, Pedal low-note bass, others off. */
    void resetLayout() noexcept;

    // ---- Configuration -------------------------------------------------------------------
    double fs_;
    std::array<std::unique_ptr<Part>, kNumParts> owned_{};  ///< Written under partMutex_.
    std::mutex partMutex_;
    Part* main_ = nullptr;

    // ---- Audio-thread state ----------------------------------------------------------------
    std::array<PartRoute, kNumParts> routes_{};
    Sequence* sequence_ = nullptr;  ///< Owned; retired through sequenceExchange_.
    size_t playerIndex_ = 0;
    int64_t playerFrame_ = 0;
    bool playing_ = false;
    std::array<bool, kNumKeys> playerHeld_{};
    float capturedMorph_ = -1.0f;  ///< Last Morph written to a take, to notice moves.
    std::array<float, 3> pedals_{};
    float expressionApplied_ = 1.0f;
    std::array<bool, kNumKeys> keyHeld_{};
    Ambience ambience_;
    Reverb reverb_;
    OutputStage output_;
    AlignedBuffer partL_, partR_, sendL_, sendR_, wetL_, wetR_, blockL_, blockR_;
    int32_t fifoPos_ = kBlockSize;  ///< Read position in blockL_/blockR_ (== kBlockSize: empty).

    // ---- Cross-thread ------------------------------------------------------------------------
    MpmcQueue<PerformanceEvent, 2048> events_;
    std::array<std::atomic<Part*>, kNumParts> parts_{};
    std::array<PartControl, kNumParts> controls_{};
    Capture capture_;
    ObjectExchange<Sequence> sequenceExchange_;
    std::atomic<int64_t> sequenceFrames_{0};
    std::atomic<int32_t> playerCommand_{kPlayerNone};
    std::atomic<bool> statPlaying_{false};
    std::atomic<int64_t> statPlayerFrame_{0};
    std::array<std::atomic<int32_t>, kNumParts> statPartVoices_{};
    std::atomic<float> morph_{kMorphBoth};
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

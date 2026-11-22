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
#include <string>
#include <string_view>

#include "core/Capture.h"
#include "core/LockFreeQueue.h"
#include "core/MidiFile.h"
#include "core/MidiParser.h"
#include "core/ObjectExchange.h"
#include "core/ModelBuilder.h"
#include "core/Parameters.h"
#include "core/Part.h"
#include "core/LiveBuffer.h"
#include "band/Band.h"
#include "band/BandChart.h"
#include "band/Dream.h"
#include "fx/Binaural.h"
#include "fx/Metronome.h"
#include "core/Looper.h"
#include "core/Performer.h"
#include "core/RenderWorkers.h"
#include "dsp/Simd.h"
#include "fx/Ambience.h"
#include "fx/OutputStage.h"
#include "fx/Reverb.h"
#include "instruments/Instrument.h"

namespace hk {

inline constexpr int32_t kScopeCapacity = 8192;
/** Number of keyboard parts (hk_part). */
inline constexpr int32_t kNumParts = 8;
inline constexpr int32_t kNumKeyboardParts = 4;
inline constexpr float kBandBalanceRangeDb = 30.0f;  ///< How far the band balance turns either side down.  ///< The rest belong to the band; keys never reach them.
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
    float peakLoad = 0.0f;          ///< Slowest recent callback, as a share of its deadline.
    uint32_t missedDeadlines = 0;   ///< Callbacks that took longer than their deadline.
    uint32_t deviceOverloads = 0;   ///< Overloads reported by the audio device.
    uint32_t shedVoices = 0;        ///< Voices the load guard has faded out.
    int32_t renderThreads = 1;      ///< Threads that can render parts, counting the audio thread.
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

    // ---- Real-time health --------------------------------------------------------------------
    /** Records an overload reported by the audio device. Any thread, including the HAL's. */
    void reportDeviceOverload() noexcept { statDeviceOverloads_.fetch_add(1, std::memory_order_relaxed); }
    /** Zeroes the counts of missed deadlines, device overloads and shed voices. */
    void resetHealthCounters() noexcept;
    /**
     * Starts helper threads that render parts on other cores. Call once, before audio runs. They
     * only work when two or more parts are sounding; a single part stays on the audio thread.
     */
    void startRenderWorkers(int32_t count, double callbackSeconds);
    /** Has the helpers join the audio device's os_workgroup_t. See RenderWorkers::setWorkgroup. */
    void setRenderWorkgroup(void* workgroup) noexcept { workers_.setWorkgroup(workgroup); }
    /** Turns the load guard on or off. It stays off in offline rendering, which has no deadline. */
    void setLoadGuard(bool enabled) noexcept { loadGuard_.store(enabled, std::memory_order_relaxed); }
    /** Presses the looper's main button, or stops or clears it. Any thread. */
    void loopCommand(Looper::Command command) noexcept {
        loopCommand_.store(static_cast<int32_t>(command), std::memory_order_release);
    }
    int32_t loopState() const noexcept { return statLoopState_.load(std::memory_order_relaxed); }
    double loopSeconds() const noexcept {
        return static_cast<double>(statLoopPosition_.load(std::memory_order_relaxed)) / fs_;
    }
    double loopLengthSeconds() const noexcept {
        return static_cast<double>(statLoopLength_.load(std::memory_order_relaxed)) / fs_;
    }
    /** Sheds voices at the next block, as the load guard does. Any thread. */
    void requestShed() noexcept { shedRequest_.store(true, std::memory_order_relaxed); }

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
    /** Parameters of `part` if it is built, else nullptr (never builds it). */
    const ParameterStore* builtPartParams(int32_t part) const noexcept;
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
    /** Playback speed, 0.25..2: slower to practise a passage. The notes keep their pitch. */
    void setPlaybackSpeed(float speed) noexcept;
    /**
     * Plays a section round and round, from `start` to `end` seconds of the sequence, and starts
     * there. Off, or a section under a quarter of a second, plays the whole sequence once.
     */
    void setPlaybackLoop(bool on, double start, double end) noexcept;
    /**
     * A click on every beat of the tempo, the first of each bar higher. While a sequence plays it
     * counts from the sequence's start at its speed, so it keeps time with a take made to it.
     * The click is never in a take.
     */
    void setMetronome(bool on, float level, int32_t beatsPerBar) noexcept;
    /**
     * Gives MIDI channel `channel` (0..15) to keyboard part `part`, or back to the keys with -1.
     * Notes held when it changes are released. False if either is out of range.
     */
    bool setChannelPart(int32_t channel, int32_t part) noexcept;
    /** The part `channel` plays, or -1 for the keys. */
    int32_t channelPart(int32_t channel) const noexcept;
    bool isPlaying() const noexcept { return statPlaying_.load(std::memory_order_relaxed); }
    double playbackSeconds() const noexcept {
        return static_cast<double>(statPlayerFrame_.load(std::memory_order_relaxed)) / fs_;
    }
    double sequenceSeconds() const noexcept {
        return static_cast<double>(sequenceFrames_.load(std::memory_order_relaxed)) / fs_;
    }

    // ---- The backing band ----------------------------------------------------------------------
    /** Reads a chart, moved up by `transpose`. Returns false, changing nothing, if it cannot be read. */
    bool setBandChart(std::string_view text, int32_t transpose);
    /** The chart as printed, in its key. */
    std::string bandChart() const;
    void setBandSettings(const BandSettings& settings, float tempo) noexcept;
    /** Starts the band now, on the shared clock. Its two parts take their style's sounds if they have none. */
    void playBand();
    /** Plays a last chord at the next bar, and stops. */
    void endBand() noexcept { bandCommand_.store(kBandEnd, std::memory_order_release); }
    /** Stops at once. */
    void stopBand() noexcept { bandCommand_.store(kBandStop, std::memory_order_release); }
    bool bandPlaying() const noexcept { return statBandPlaying_.load(std::memory_order_relaxed); }
    bool bandEnding() const noexcept { return statBandEnding_.load(std::memory_order_relaxed); }
    int32_t bandBar() const noexcept { return statBandBar_.load(std::memory_order_relaxed); }
    int32_t bandBeat() const noexcept { return statBandBeat_.load(std::memory_order_relaxed); }
    int32_t bandBars() const noexcept { return bandBars_.load(std::memory_order_relaxed); }
    int32_t bandPass() const noexcept { return statBandPass_.load(std::memory_order_relaxed); }
    bool bandCountingIn() const noexcept { return statBandCounting_.load(std::memory_order_relaxed); }
    /**
     * Balance between the band and the keyboard parts, -1..1. Above 0 it turns the keyboard parts
     * down, by up to kBandBalanceRangeDb, while the band plays; below 0 it turns the band down. It
     * belongs to the mix, not to any patch, so a change of patch keeps it.
     */
    void setBandBalance(float balance) noexcept {
        bandBalance_.store(std::clamp(balance, -1.0f, 1.0f), std::memory_order_relaxed);
    }
    float bandBalance() const noexcept { return bandBalance_.load(std::memory_order_relaxed); }
    /**
     * A comping lesson's hits, from a little behind now to two bars ahead, and where the band is,
     * for drawing them ahead of time. Any thread.
     */
    int32_t compForecast(CompHit* out, int32_t capacity, CompState& state) const noexcept;
    /** The band's chord as a bit per pitch class from C, or 0 with nothing playing. */
    uint32_t bandChordNotes() const noexcept { return statBandChordNotes_.load(std::memory_order_relaxed); }
    /** Its root, 0 (C) to 11, or -1. */
    int32_t bandChordRoot() const noexcept { return statBandChordRoot_.load(std::memory_order_relaxed); }
    /** The scale a soloist would reach for over it, as pitch classes from C, or 0. */
    uint32_t bandChordScale() const noexcept { return statBandChordScale_.load(std::memory_order_relaxed); }

    // ---- Dream: slow music that plays itself, on the band's parts --------------------------------
    /**
     * The mood and seed apply from the next play; key, density, the timer, the tuning (A4 in Hz,
     * on the dream's parts only) and the binaural beat (Hz, 0 for none) straight away. Control thread.
     */
    void setDreamSettings(int32_t mood, const DreamSettings& settings, uint32_t seed, float a4Hz = 440.0f,
                          float beatHz = 0.0f) noexcept;
    /** Starts a new piece now, stopping the band. Control thread: it sets up the band's parts. */
    void playDream();
    /** Fades out over `seconds`, then stops. Safe from any thread. */
    void endDream(float seconds) noexcept;
    /** Stops at once. Safe from any thread. */
    void stopDream() noexcept { dreamCommand_.store(kDreamStop, std::memory_order_release); }
    bool dreamPlaying() const noexcept { return statDreamPlaying_.load(std::memory_order_relaxed); }
    bool dreamEnding() const noexcept { return statDreamEnding_.load(std::memory_order_relaxed); }
    double dreamSeconds() const noexcept { return statDreamSeconds_.load(std::memory_order_relaxed); }
    float dreamLevel() const noexcept { return statDreamLevel_.load(std::memory_order_relaxed); }
    uint32_t dreamChordNotes() const noexcept { return statDreamChordNotes_.load(std::memory_order_relaxed); }
    int32_t dreamChordRoot() const noexcept { return statDreamChordRoot_.load(std::memory_order_relaxed); }
    uint32_t dreamScale() const noexcept { return statDreamScale_.load(std::memory_order_relaxed); }
    /**
     * What the dream plays now and in the next 24 seconds, for drawing it ahead of time. Any thread;
     * `now` is set to the dream's clock in seconds at the moment the list was made.
     */
    int32_t dreamForecast(DreamEvent* out, int32_t capacity, double& now) const noexcept;
    /** Home now, which may have wandered from the key asked for; -1 when not playing. */
    int32_t dreamHome() const noexcept { return statDreamHome_.load(std::memory_order_relaxed); }
    /** In a mood that breathes, how full the lungs are, 0..1; -1 otherwise. */
    float dreamBreath() const noexcept { return statDreamBreath_.load(std::memory_order_relaxed); }
    /** Which of its mood's two modes the piece plays in, 0 or 1. */
    int32_t dreamMode() const noexcept { return statDreamMode_.load(std::memory_order_relaxed); }

    EngineStatus status() const noexcept;
    int32_t keyStates(float* levels, uint8_t* held, int32_t count) const noexcept;
    int32_t readScope(float* out, int32_t count) const noexcept;
    double sampleRate() const noexcept { return fs_; }

private:
    // MidiHandler (called from the thread that calls sendMidi).
    void onNoteOn(int32_t channel, int32_t note, float velocity) override;
    void onNoteOff(int32_t channel, int32_t note) override;
    void onController(int32_t controller, float value) override;
    void onProgramChange(int32_t program) override { applyPreset(program); }
    void onPitchBend(int32_t channel, float value) override;
    /** Gives the pitch wheel to the keyboard parts, or one part, and takes it down for a take. */
    void bendParts(const PerformanceEvent& e) noexcept;

    static constexpr int32_t kPlayerNone = 0, kPlayerPlay = 1, kPlayerStop = 2;
    static constexpr int32_t kBandNone = 0, kBandPlay = 1, kBandEnd = 2, kBandStop = 3;
    static constexpr int32_t kDreamNone = 0, kDreamPlay = 1, kDreamEnd = 2, kDreamStop = 3;
    class BandOutput;

    /** Everything the audio thread keeps for one part. */
    struct PartRoute {
        Part* part = nullptr;
        bool live = false;                       ///< Enabled and receiving notes.
        bool ringing = false;                    ///< Disabled, with a tail still sounding.
        std::array<int8_t, kNumKeys> sounding{}; ///< Played key -> sounding key, or -1.
        std::array<float, kNumKeys> lowHeld{};   ///< Low-note priority: velocity of held keys.
        Performer performer;                     ///< Arpeggiator, strum and Chord Follow.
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
    /** Brings one part's route in line with its settings, and begins its block if it sounds. */
    void updateRoute(size_t part) noexcept;
    /** A Play has arrived: the band's parts it asked for are on, and live from this block. */
    void wakeBandParts() noexcept;
    void processEvents() noexcept;
    void dispatch(const PerformanceEvent& e) noexcept;
    void updatePlayer() noexcept;
    void stopPlayer() noexcept;
    /** Lets go of what the sequence holds, its pedals included, and plays on. */
    void releasePlayer() noexcept;
    /** Plays a sequence event addressed to one part, past the keys (see `PerformanceEvent::part`). */
    void playToPart(const PerformanceEvent& e) noexcept;
    /** Plays a note from a keyboard of its own (see `PerformanceEvent::keyboard`). */
    void playOwnKeyboard(const PerformanceEvent& e) noexcept;
    /** Moves playback to `frame` of the sequence. */
    void seekPlayer(double frame) noexcept;
    /** The loop section in frames of the sequence, if one is set. */
    bool playerLoop(double& start, double& end) const noexcept;
    /** Clicks the beats that fall in this block. */
    void tickMetronome() noexcept;
    /** A key for one part, through its performer. `anyKey` skips its key and velocity ranges. */
    void routeNoteOn(size_t part, int32_t key, float velocity, bool anyKey = false) noexcept;
    void routeNoteOff(size_t part, int32_t key) noexcept;
    void startKey(PartRoute& route, const PartControl& control, int32_t key, float velocity) noexcept;
    void stopKey(PartRoute& route, int32_t key) noexcept;
    void refreshLowNote(size_t part) noexcept;
    void clearRoute(PartRoute& route) noexcept;
    void mixParts() noexcept;
    /** Renders one entry of renderOrder_. Runs on any of the render threads. */
    void renderPart(int32_t index) noexcept;
    /** Fades voices out when the load guard, or a caller, has asked for it. */
    void shedIfRequested() noexcept;
    /** Rough start: how many parts will render in the next block. */
    int32_t soundingParts() const noexcept;
    /** How much of a part goes to the room. */
    float partSend(const Part& part) const noexcept;
    /** Reads each part's playing tools into its performer. */
    void configurePerformers() noexcept;
    /** Carries out what the player asked of the band, and picks up a new chart. */
    void updateBand(BandOutput& output) noexcept;
    BandSettings readBandSettings() const noexcept;
    /** Carries out what the player asked of the dream. */
    void updateDream(BandOutput& output) noexcept;
    DreamSettings readDreamSettings() const noexcept;
    /** Advances the shared clock, the performers and the looper by one block. */
    void updatePlaying() noexcept;
    /** Reads a part's playing tools from its parameters. */
    Performer::Settings performerSettings(const Part& part) const noexcept;
    /** Starts a note on a part, past the performer. */
    void soundKey(size_t part, int32_t key, float velocity) noexcept;
    void silenceKey(size_t part, int32_t key) noexcept;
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
    /** Keys and pedals a sequence holds down on one part directly, to let go of when it stops. */
    std::array<std::array<bool, kNumKeys>, kNumParts> playerPartHeld_{};
    /** Keys held on each part's own keyboard (audio thread). */
    std::array<std::array<bool, kNumKeys>, kNumKeyboardParts> ownHeld_{};
    /** The part each MIDI channel plays, or -1 for the keys (any thread writes, see setChannelPart). */
    std::array<std::atomic<int8_t>, 16> channelPart_{};
    /** True for a part that a channel plays: the keys leave it alone. */
    std::array<std::atomic<bool>, kNumKeyboardParts> ownKeyboard_{};
    std::array<std::array<float, 3>, kNumParts> playerPartPedals_{};
    double playerPosition_ = 0.0;     ///< Frames of the sequence played; it moves at the speed.
    double playerBlockStart_ = 0.0;   ///< Where this block began, for the metronome.
    std::atomic<float> playerSpeed_{1.0f};
    std::atomic<bool> playerLoopOn_{false};
    std::atomic<double> playerLoopStart_{0.0}, playerLoopEnd_{0.0};
    Metronome metronome_;
    std::atomic<bool> metronomeOn_{false};
    std::atomic<float> metronomeLevel_{0.6f};
    std::atomic<int32_t> metronomeBar_{4};
    bool metronomeWasOn_ = false;
    double beatAtBlockStart_ = 0.0;
    float capturedMorph_ = -1.0f;  ///< Last Morph written to a take, to notice moves.
    std::array<float, 3> pedals_{};  ///< What the parts have: the higher of the foot and the sequence.
    std::array<float, 3> footPedals_{}, playerPedals_{};  ///< Who holds each pedal, so one can let go alone.
    bool fromPlayer_ = false;        ///< The event being dispatched comes from the sequence.
    float expressionApplied_ = 1.0f;
    std::array<bool, kNumKeys> keyHeld_{};
    Ambience ambience_;
    Reverb reverb_;
    /**
     * The dream's own room. While a dream plays its parts (and its surroundings) go here, in the
     * mood's room, and the keyboard keeps its patch's room: a note let go under the pedal then
     * stops as it should, rather than ringing on for seconds in the mood's hall.
     */
    Reverb dreamReverb_;
    AlignedBuffer dreamL_, dreamR_, dreamSendL_, dreamSendR_, dreamWetL_, dreamWetR_, dreamExtraL_, dreamExtraR_;
    bool dreamApart_ = false;        ///< This block, the band's parts are summed into dreamL_/R_.
    bool dreamSendDiffers_ = false;
    int32_t dreamRoomBlocks_ = 0;    ///< Blocks the dream's room rings on after the dream stops.
    ReverbSettings dreamRoom_;       ///< The last dream's room and mix, for its tail.
    float dreamRoomMix_ = 0.0f;
    OutputStage output_;
    std::array<AlignedBuffer, kNumParts> partL_{}, partR_{};  ///< Main uses the block buffers.
    AlignedBuffer sendL_, sendR_, wetL_, wetR_, blockL_, blockR_;
    std::array<int32_t, kNumParts> renderOrder_{};  ///< Parts rendering this block.
    int32_t renderCount_ = 0;
    bool parallelCallback_ = false;                 ///< The helpers are awake for this callback.
    float peakLoad_ = 0.0f;
    int32_t shedCooldown_ = 0;                      ///< Callbacks before the guard may act again.
    RenderWorkers workers_;
    double beat_ = 0.0;       ///< The shared clock, in beats.
    double clockSeconds_ = 0.0;
    Dream dream_;
    float dreamBus_ = 1.0f;  ///< Audio thread: the dream's fade on the band's parts, glided.
    std::atomic<int32_t> dreamCommand_{kDreamNone}, dreamMood_{0}, dreamKey_{0}, dreamScale_{0};
    /** The mood whose sounds the dream's parts hold, whose tuning they are given. Control thread. */
    int32_t dreamPartsMood_ = 0;
    std::atomic<uint32_t> dreamSeed_{1};
    std::atomic<float> dreamDensity_{0.5f}, dreamMinutes_{0.0f}, dreamFade_{8.0f};
    std::atomic<uint32_t> dreamListen_{0};
    // Right notes: the key each key sounds, plus one (0 for none), and how many keys sound each.
    std::array<uint8_t, kNumKeys> rightKey_{};
    std::array<uint8_t, kNumKeys> rightCount_{};
    std::atomic<bool> statDreamPlaying_{false}, statDreamEnding_{false};
    std::atomic<double> statDreamSeconds_{0.0};
    std::atomic<float> statDreamLevel_{0.0f}, statDreamBreath_{-1.0f};
    std::atomic<uint32_t> statDreamChordNotes_{0}, statDreamScale_{0};
    std::atomic<int32_t> statDreamChordRoot_{-1}, statDreamHome_{-1}, statDreamMode_{0};
    std::atomic<float> dreamA4_{440.0f}, dreamBeat_{0.0f};
    BinauralBeat binaural_;
    // The dream's forecast, written by the audio thread under a sequence count: odd while writing.
    static constexpr int32_t kForecastSize = 128;
    std::array<DreamEvent, kForecastSize> forecast_{};
    int32_t forecastCount_ = 0;
    double forecastNow_ = 0.0;
    std::atomic<uint32_t> forecastSeq_{0};
    int32_t forecastCountdown_ = 0;
    // A comping lesson's hits, under the same count.
    static constexpr int32_t kCompForecastSize = 48;
    std::array<CompHit, kCompForecastSize> compForecast_{};
    int32_t compForecastCount_ = 0;
    CompState compState_{};
    /** Writes the forecasts, every few blocks. Audio thread. */
    void publishForecast() noexcept;
    /** Gives the dream's parts its tuning. Control thread. */
    void tuneDreamParts(float a4Hz);
    bool dreamOwnsParts_ = false;  ///< Control thread: the band's parts have the dream's sounds.
    std::unique_ptr<Looper> looper_;
    Band band_;
    const BandChart* bandChart_ = nullptr;
    std::array<bool, kNumKeys> bandKeys_{};  ///< Keys the left hand gave to the band, not the parts.
    bool bandFollowing_ = false;
    double bandOrigin_ = 0.0;  ///< The shared clock's beat at the band's first bar, for the click's accent.
    LiveBuffer live_;         ///< What the parts played, for Particles.
    bool liveWanted_ = false; ///< Some part is reading it.
    AlignedBuffer liveL_, liveR_;
    AlignedBuffer sendExtraL_, sendExtraR_;  ///< Room send beyond the full mix, from parts that differ.
    bool sendDiffers_ = false;
    bool loopPlayback_ = false;  ///< A note is coming from the loop, so it is not recorded again.
    int32_t fifoPos_ = kBlockSize;  ///< Read position in blockL_/blockR_ (== kBlockSize: empty).

    // ---- Cross-thread ------------------------------------------------------------------------
    MpmcQueue<PerformanceEvent, 2048> events_;
    std::array<std::atomic<Part*>, kNumParts> parts_{};
    std::array<PartControl, kNumParts> controls_{};
    Capture capture_;
    ObjectExchange<BandChart> bandExchange_;
    std::string bandChartText_;  ///< Control thread only.
    std::atomic<int32_t> bandCommand_{kBandNone}, bandBars_{0}, bandStyle_{0}, bandSplit_{59};
    std::atomic<float> bandTempo_{120.0f}, bandSwing_{-1.0f}, bandBusy_{0.5f}, bandFeel_{0.5f};
    std::atomic<bool> bandFollow_{false};
    std::atomic<bool> statBandPlaying_{false}, statBandEnding_{false};
    std::atomic<int32_t> statBandBar_{0}, statBandBeat_{0}, statBandPass_{0};
    std::atomic<bool> statBandCounting_{false};
    std::atomic<uint32_t> bandMuted_{0};
    std::atomic<int32_t> bandLoopFirst_{-1}, bandLoopLast_{-1}, bandCountIn_{0}, bandChoruses_{0};
    std::atomic<int32_t> bandCompVoicing_{0}, bandCompRhythm_{0};
    std::atomic<int32_t> bandIntro_{0}, bandEnding_{0}, bandLead_{0};
    std::atomic<uint32_t> bandSeed_{1};
    std::atomic<float> bandBalance_{0.0f};
    std::atomic<uint32_t> bandPartsWanted_{0};  ///< A bit per band part the last Play asked for.
    std::atomic<uint32_t> statBandChordNotes_{0}, statBandChordScale_{0};
    std::atomic<int32_t> statBandChordRoot_{-1};
    float keysBus_ = 1.0f, bandBus_ = 1.0f;  ///< Audio thread: the balance, glided so a move never clicks.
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
    std::atomic<float> statPeakLoad_{0.0f};
    std::atomic<uint32_t> statMissedDeadlines_{0};
    std::atomic<uint32_t> statDeviceOverloads_{0};
    std::atomic<uint32_t> statShedVoices_{0};
    std::atomic<bool> loadGuard_{false};
    std::atomic<bool> shedRequest_{false};
    std::atomic<int32_t> loopCommand_{0};
    std::atomic<int32_t> statLoopState_{0};
    std::atomic<uint32_t> statLoopPosition_{0}, statLoopLength_{0};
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

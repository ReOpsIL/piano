/**
 * @file Looper.h
 * @brief Records notes, plays them round, and takes overdubs.
 *
 * It records notes rather than sound. That costs no memory worth mentioning, and it means a loop
 * plays through the parts as they are now: change a patch and the loop changes with it, or turn a
 * part off to mute what it played. Notes are recorded per part, so an overdub on another part
 * keeps its own sound.
 *
 * Runs entirely on the audio thread, with fixed storage. The first press arms it and the first
 * note starts it, so a loop never begins with silence. The next press closes the loop.
 */
#pragma once

#include <array>
#include <cstdint>

namespace hk {

class Looper {
public:
    enum class State : int32_t { Empty, Armed, Recording, Playing, Overdubbing, Stopped };
    enum class Command : int32_t { None, Next, Stop, Clear };

    struct Event {
        uint32_t frame = 0;
        uint8_t part = 0;
        uint8_t kind = 0;  ///< 0 note on, 1 note off, 2 sustain pedal.
        uint8_t key = 0;
        float value = 0.0f;
    };

    /** Where playback goes. */
    class Sink {
    public:
        virtual void noteOn(int32_t part, int32_t key, float velocity) noexcept = 0;
        virtual void noteOff(int32_t part, int32_t key) noexcept = 0;
        virtual void sustain(float value) noexcept = 0;

    protected:
        ~Sink() = default;
    };

    static constexpr int32_t kMaxEvents = 16384;
    static constexpr int32_t kParts = 4;
    static constexpr int32_t kKeys = 128;

    explicit Looper(double sampleRate) : maxFrames_(static_cast<uint32_t>(600.0 * sampleRate)) {}

    /** Carries out a command from the player. */
    void command(Command command, Sink& sink) noexcept;
    /** Advances one block of `frames`, sending out what falls inside it. */
    void process(int32_t frames, Sink& sink) noexcept;

    void recordNoteOn(int32_t part, int32_t key, float velocity) noexcept;
    void recordNoteOff(int32_t part, int32_t key) noexcept;
    void recordSustain(float value) noexcept;

    State state() const noexcept { return state_; }
    uint32_t position() const noexcept { return position_; }
    uint32_t length() const noexcept { return length_; }
    int32_t eventCount() const noexcept { return count_; }

private:
    bool capturing() const noexcept { return state_ == State::Recording || state_ == State::Overdubbing; }
    void add(uint8_t kind, int32_t part, int32_t key, float value) noexcept;
    void closeLoop() noexcept;
    /** Ends, where the loop is now, the notes an overdub still has down. */
    void endOverdub() noexcept;
    void mergeOverdub() noexcept;
    void releaseSounding(Sink& sink) noexcept;
    void send(const Event& event, Sink& sink) noexcept;

    uint32_t maxFrames_;
    State state_ = State::Empty;
    uint32_t position_ = 0, length_ = 0;
    int32_t next_ = 0;  ///< Next event to play.

    std::array<Event, kMaxEvents> events_{};  ///< By frame.
    int32_t count_ = 0;
    std::array<Event, kMaxEvents> overdub_{};  ///< This pass's new events, in the order played.
    int32_t overdubCount_ = 0;
    std::array<Event, kMaxEvents> merged_{};

    std::array<std::array<bool, kKeys>, kParts> held_{};      ///< Live notes being recorded.
    std::array<std::array<bool, kKeys>, kParts> sounding_{};  ///< Notes the loop has down.
    bool sustainDown_ = false;
};

}  // namespace hk

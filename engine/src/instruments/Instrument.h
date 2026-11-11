/**
 * @file Instrument.h
 * @brief Interface implemented by every sound engine (acoustic piano, electric piano, organ).
 *
 * The Engine owns all instruments for the lifetime of the engine and routes
 * performance events to the active one (selected by the "instrument"
 * parameter). When the instrument changes, the previous one receives
 * allNotesOff() and keeps rendering until isSilent(), so switching presets
 * while playing never clicks.
 *
 * All methods except the constructor/destructor run on the audio thread and
 * must be real-time safe. Instruments read their parameters directly from the
 * shared ParameterStore (relaxed atomics).
 */
#pragma once

#include <cstdint>

namespace hk {

enum class Pedal : uint8_t { Sustain = 0, Sostenuto = 1, Soft = 2 };

/** Number of keys addressed by instruments: index 0 = MIDI 21 (A0) ... 87 = MIDI 108 (C8). */
inline constexpr int32_t kNumKeys = 88;
/** Fixed internal block size every instrument renders. */
inline constexpr int32_t kBlockSize = 64;

class Instrument {
public:
    virtual ~Instrument() = default;

    /** A key went down. velocity in (0, 1]. */
    virtual void noteOn(int32_t key, float velocity) noexcept = 0;
    /** A key came up. */
    virtual void noteOff(int32_t key) noexcept = 0;
    /** Pedal position 0..1 (instruments ignore pedals they do not have). */
    virtual void setPedal(Pedal pedal, float value) noexcept { (void)pedal; (void)value; }
    /** The shared tempo in beats per minute, for anything that follows it. */
    virtual void setTempo(float bpm) noexcept { (void)bpm; }
    /** Swell / expression pedal 0..1 (default 1). */
    virtual void setExpression(float value) noexcept { (void)value; }
    /**
     * The pitch wheel, in semitones from no bend (the part has applied the patch's range). An
     * instrument follows it with `BendGlide`; a piano and a drum kit ignore it, as they cannot bend.
     */
    virtual void setPitchBend(float semitones) noexcept { (void)semitones; }
    /** Releases everything with a short fade (instrument switch, panic). */
    virtual void allNotesOff() noexcept = 0;

    /** Renders one block of kBlockSize stereo samples, overwriting the buffers. */
    virtual void render(float* left, float* right) noexcept = 0;

    /**
     * Fades out up to `count` of the quietest voices to free up time, returning how many went.
     * The load guard calls this close to an audio deadline: a thinner chord is better than a click.
     */
    virtual int32_t shedVoices(int32_t count) noexcept {
        (void)count;
        return 0;
    }

    /** True when the instrument produces (and will keep producing) silence. */
    virtual bool isSilent() const noexcept = 0;

    // Monitoring (audio thread; the Engine republishes to atomics).
    virtual int32_t activeVoices() const noexcept = 0;
    /** Perceptual level 0..1 of a key for the on-screen keyboard. */
    virtual float keyLevel(int32_t key) const noexcept = 0;
};

}  // namespace hk

/**
 * @file Performer.h
 * @brief What stands between the keys and one part: arpeggiator, strum and Chord Follow.
 *
 * A single player has two hands and one pedal. These turn a held chord into movement, or a left
 * hand into a bass line as well.
 *
 *   keys ──► Chord Follow ──► arpeggiator or strum ──► the part
 *
 * Chord Follow replaces the keys held with the root of their chord, down in the bass register, so
 * it can feed the arpeggiator as well: a left-hand chord becomes a walking bass.
 *
 * Time comes in from a clock shared by every part, so arpeggios on different parts stay together.
 * The first note of an arpeggio sounds at once, because a delay under the fingers feels like lag.
 * The arpeggio then joins the shared grid: a key pressed just before a grid line counts as being
 * on it, which avoids a flam of two notes close together.
 *
 * All of it runs on the audio thread, with fixed storage. Set to nothing, keys pass straight through.
 */
#pragma once

#include <array>
#include <cstdint>

#include "instruments/Instrument.h"

namespace hk {

/** Where a performer's notes go. */
class PerformerSink {
public:
    virtual void noteOn(int32_t key, float velocity) noexcept = 0;
    virtual void noteOff(int32_t key) noexcept = 0;

protected:
    ~PerformerSink() = default;
};

class Performer {
public:
    enum class Mode : int32_t { Up, Down, UpDown, Random, AsPlayed };
    enum class Follow : int32_t { Off, Root, RootFifth, RootFifthOctave };

    struct Settings {
        bool arpeggiate = false;
        Mode mode = Mode::Up;
        int32_t stepsPerBeat = 2;
        int32_t octaves = 1;
        float gate = 0.5f;      ///< Share of a step each note sounds.
        bool hold = false;      ///< The arpeggio keeps running after the keys are released.
        float strumSeconds = 0.0f;  ///< Between the notes of a chord.
        Follow follow = Follow::Off;

        bool operator==(const Settings&) const = default;
    };

    /** True when keys pass straight through. */
    bool idle() const noexcept {
        return !settings_.arpeggiate && settings_.strumSeconds <= 0.0f && settings_.follow == Follow::Off &&
               sounding_ < 0 && pendingCount_ == 0;
    }

    /**
     * True if the performer took this key when it went down. A key pressed before a tool was turned
     * on is not its to release, and it has to end the way it began, or the note would stick.
     */
    bool tracks(int32_t key) const noexcept;
    /** Applies settings, ending whatever a mode left behind if it was just turned off. */
    void configure(const Settings& settings, PerformerSink& sink) noexcept;
    void keyOn(int32_t key, float velocity, PerformerSink& sink) noexcept;
    void keyOff(int32_t key, PerformerSink& sink) noexcept;
    /** One block. `beat` is the shared clock in beats; `seconds` runs with real time. */
    void tick(double beat, double seconds, PerformerSink& sink) noexcept;
    /** Forgets everything without sounding anything: the part has already been told to stop. */
    void reset() noexcept;

private:
    static constexpr int32_t kMaxHeld = 16;
    static constexpr int32_t kMaxPending = 16;
    static constexpr double kChordWindowSeconds = 0.05;  ///< Notes this close together are one chord.
    static constexpr int32_t kFollowLowest = 7;          ///< E1, as a key index.

    struct Held {
        int32_t key = 0;
        float velocity = 0.0f;
        bool down = true;  ///< Still under a finger. Under hold a key stays in the chord after it is let go.
    };
    struct Pending {
        int32_t key = 0;
        float velocity = 0.0f;
        double due = 0.0;
    };

    void press(int32_t key, float velocity, PerformerSink& sink) noexcept;
    void release(int32_t key, PerformerSink& sink) noexcept;
    void refreshFollow(PerformerSink& sink) noexcept;
    void step(PerformerSink& sink) noexcept;
    void stopArpeggio(PerformerSink& sink) noexcept;
    /** Sounds, now, the notes of a strum still waiting their turn. */
    void flushPending(PerformerSink& sink) noexcept;
    /** Hold was switched off: the chord shrinks to the keys still down. */
    void dropReleased(PerformerSink& sink) noexcept;
    int32_t arpeggioLength() const noexcept;
    Held arpeggioNote(int32_t position) noexcept;

    Settings settings_{};
    std::array<Held, kMaxHeld> held_{};   ///< Arpeggiator input, in the order pressed.
    int32_t heldCount_ = 0;
    int32_t keysDown_ = 0;                ///< Physically down, which differs from held_ under hold.
    std::array<Pending, kMaxPending> pending_{};
    int32_t pendingCount_ = 0;
    int32_t strumCount_ = 0;
    double lastPress_ = -1.0, now_ = 0.0, beat_ = 0.0;

    int64_t lastGrid_ = 0;
    int32_t position_ = 0;
    int32_t direction_ = 1;
    int32_t sounding_ = -1;               ///< Key the arpeggio has down.
    double offBeat_ = 0.0;
    uint32_t random_ = 0x13572468u;

    std::array<float, kNumKeys> followKeys_{};
    std::array<int32_t, 3> followNotes_{-1, -1, -1};
    float followVelocity_ = 0.7f;
};

}  // namespace hk

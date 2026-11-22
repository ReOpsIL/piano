/**
 * @file Dream.h
 * @brief A player that makes slow, endless music by itself, for listening or sleep.
 *
 * It follows Brian Eno's tape-loop method. Each phrase repeats, but each loop has its own length,
 * so the loops drift against each other and the combination effectively never repeats. Every
 * phrase is still short enough to sound composed rather than random. Under the loops a pad rests
 * on one chord for half a minute or so, then moves to another chord of the same mode.
 *
 * Variety is what keeps an hour of it from wearing thin, so it varies at three time scales:
 *  - **Each piece** (from its seed) picks one of a few sounds for every voice, one of two modes,
 *    its surroundings, and its own loop lengths. Two Sleep pieces need not share a single sound.
 *  - **Each section**, every few minutes, moves the energy: fuller or emptier, the phrases resting
 *    or an octave higher, and after a while a move to a neighbouring key and back.
 *  - **Each chord and phrase** has a colour or a shape of its own: open, sus, seventh or inverted
 *    chords; single notes, arpeggios, or a call answered a step higher. A loop changes a note now
 *    and then, so over an hour the piece slowly becomes another one.
 *
 * Like the band it is a player, not a sequencer. The same mood, seed and settings play the same
 * piece. It plays on the band's four parts, which the keyboard does not reach, so you can play
 * along. Everything runs on the audio thread with fixed storage, on the engine's clock in seconds.
 */
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>

#include "band/Band.h"
#include "fx/Ambience.h"
#include "fx/Reverb.h"

namespace hk {

/** What one of a dream's four voices does. */
enum class DreamRole : uint8_t {
    None,
    Phrases,  ///< The loops: a few notes each, repeating at their own lengths.
    Pad,      ///< Holds the chord, and moves with it.
    Drone,    ///< Holds home and its fifth, low, moving only with the key.
    Glints,   ///< Now and then holds one high note of the chord for a few seconds.
    Rhythm,   ///< Plays the mood's cycle of strokes on hand drums (a tala, an iqa'), softly.
};

struct DreamVoice {
    DreamRole role = DreamRole::None;
    std::array<const char*, 3> sounds{};  ///< Factory patches; each piece picks one. Null past the end.
    float levelDb = 0.0f;
    int32_t octave = 4;                   ///< Where it plays: the octave of its lowest note, 4 = middle C.
    float orbit = 0.0f;                   ///< 0 still .. 1 circles all the way from ear to ear.
};

struct DreamMood {
    const char* name;
    const char* description;
    std::array<DreamVoice, 4> voices;               ///< On the band's guitar, bass, drums and keys parts.
    std::array<std::array<int8_t, 7>, 2> modes;     ///< Semitones above home of each degree; each piece picks one.
    float chordSeconds;                             ///< How long a chord lasts, on average.
    std::array<float, 3> loopSeconds;               ///< The phrase loops' lengths, before each piece moves them.
    float orbitSeconds;                             ///< One circle.
    std::array<int8_t, 3> scenes;                   ///< Surroundings (AmbienceScene numbers) to pick from; 0 is none.
    float sceneLevel;
    ReverbSettings room;                            ///< In place of the patch's room while it plays.
    float roomMix;
    /**
     * Steps of each mode the phrases step past, a bit per step (bit 0 is home), 0 for none. Leaving
     * out the two notes a semitone from a neighbour makes a five-note scale, in which no two
     * notes of a phrase can rub, however the loops fall against each other.
     */
    std::array<uint8_t, 2> skip{};
    /**
     * One breath, in seconds, or 0 for none. The pads and the drone swell as you breathe in and
     * fall as you breathe out, so the music can pace slow breathing.
     */
    float breathSeconds = 0.0f;
    float breathIn = 0.4f;  ///< The share of a breath spent breathing in.

    // ---- Music of other traditions. The defaults leave every mood above exactly as it was. ----

    /**
     * A tuning from Temperament.h (a maqam's quarter tones, a raga's intonation, slendro or pelog),
     * set on the dream's parts and centred on home while it plays; 0 leaves the parts' own.
     */
    int8_t temperament = 0;
    /**
     * Drone music, as a raga or a maqam is played: the pad holds home and its drone note throughout
     * (no third, no chord changes), home never wanders, and a phrase may lean on a note a semitone
     * from the drone, which is how these scales are heard.
     */
    bool still = false;
    /** The drone's second note above home: 7 (Pa, the fifth), or 5 (Ma) for a raga without a fifth. */
    int8_t droneStep = 7;
    /**
     * Semitones a degree of each mode moves by when a phrase comes down through it: a raga's
     * descending form, or Rast's B half-flat that becomes B flat on the way down. 0 for none.
     */
    std::array<std::array<int8_t, 7>, 2> down{};
    /** Degrees a long note of a phrase rests on (a raga's vadi and samvadi), a bit per degree; 0 for any. */
    uint8_t dwell = 0;
    /** The chance a phrase note is reached from a quick grace note a step above, as these traditions ornament. */
    float grace = 0.0f;
    /**
     * A cycle of strokes for a Rhythm voice, one character a step: D a deep open stroke (dha, doum),
     * d the same soft, T a high open stroke (na, tek), t the same soft, k a muted tap (ka), g the low
     * drum alone (ge), and . a rest. Null for none.
     */
    const char* rhythm = nullptr;
    float rhythmBpm = 0.0f;   ///< Beats a minute of the cycle.
    int8_t stepsPerBeat = 1;  ///< Characters of `rhythm` to a beat.
    /** Where its music comes from, for the page ("Hindustani raga"); empty for the moods above. */
    const char* tradition = "";
    /** Its cycle's name and length ("Keherwa, 8 beats"), empty with none. */
    const char* cycle = "";
};

/**
 * A scale that can take the place of a mood's own modes: the Western and jazz scales. Each has
 * seven steps, as the dream's chords are built from every other step; a scale of five or six notes
 * leaves the rest out of its phrases (`skip`). Eight-note scales (bebop, diminished) do not fit
 * seven steps and are not offered.
 */
struct DreamScale {
    const char* name;
    const char* family;           ///< "Major and its modes", "Minor", "Pentatonic and blues", "Jazz".
    std::array<int8_t, 7> steps;  ///< Semitones above home.
    uint8_t skip = 0;             ///< Steps the phrases leave out, a bit per step.
};

/** The scales a player may choose; index 0 is the mood's own and has no steps. */
std::span<const DreamScale> dreamScales() noexcept;

std::span<const DreamMood> dreamMoods() noexcept;

/** What a piece is made of, worked out from its mood and seed alone. */
struct DreamPlan {
    std::array<int8_t, 4> sound{};       ///< Which of each voice's sounds, or -1 for a voice with none.
    int32_t mode = 0;
    int32_t scene = 0;
    std::array<float, 3> loopSeconds{};
    float chordSeconds = 30.0f;
};

DreamPlan dreamPlan(int32_t mood, uint32_t seed) noexcept;
/** The patch a voice of a piece plays, or null. */
const char* dreamSound(int32_t mood, const DreamPlan& plan, int32_t voice) noexcept;
/** The name of a scene, for the page. */
std::string_view dreamSceneName(int32_t scene) noexcept;

/** Something a dream is playing or is about to, for drawing it ahead of time. */
struct DreamEvent {
    enum Kind : uint8_t { Phrase, Pad, Drone, Glint, Chord, Stroke };
    double at = 0.0;          ///< Seconds since the dream started.
    float length = 0.0f;      ///< Seconds it sounds; for a chord, until the next.
    float certainty = 1.0f;   ///< 1 will play as shown; less, it may change or not come.
    uint32_t chordNotes = 0;  ///< For a chord: its notes, a bit per pitch class from C.
    int16_t midi = 0;         ///< For a chord: its root, 0 (C) to 11.
    uint8_t voice = 0;
    Kind kind = Phrase;
    bool yours = false;       ///< A note the player played, coming back in a loop.
};

/** How a dream answers the player at the keyboard. Each can be turned on by itself. */
enum DreamListen : uint32_t {
    kDreamMakeRoom = 1u << 0,      ///< The phrases and sparkles step back while you play.
    kDreamWaitForMe = 1u << 1,     ///< The chord holds while you play, up to a chord's length more.
    kDreamFollowChords = 1u << 2,  ///< A chord of the key you hold becomes the pad's chord.
    kDreamEchoMe = 1u << 3,        ///< A phrase you play comes back in a loop, in the dream's sound.
    kDreamRightNotes = 1u << 4,    ///< Every key plays a note of the scale (the engine does this).
};

/**
 * The note of `scale` (a bit per pitch class) nearest `midi`: itself if it is in the scale, else a
 * neighbour, a note of `chord` first, then the one above.
 */
int32_t dreamRightNote(int32_t midi, uint32_t scale, uint32_t chord) noexcept;

struct DreamSettings {
    int32_t key = 0;        ///< Pitch class of home, 0 = C. A change waits for the next chord.
    float density = 0.5f;   ///< 0 sparse .. 1 fuller: more loops, fewer silences.
    float minutes = 0.0f;   ///< Fades out and stops after this long; 0 goes on.
    uint32_t listen = 0;    ///< DreamListen flags.
    int32_t scale = 0;      ///< A scale of dreamScales() in place of the mood's modes; 0 keeps them. Waits for a chord.
};

class Dream {
public:
    using Sink = Band::Sink;
    static constexpr int32_t kVoices = 4;
    static constexpr int32_t kLoops = 3;
    /** How long a timer's fade takes, ending inside the time asked for. */
    static constexpr double kTimerFadeSeconds = 90.0;

    /**
     * Begins a new piece now. The same mood, seed and settings play the same piece: the settings
     * come in here because the first round of every loop is written before the first tick, and
     * would otherwise be written with whatever the piece before left behind.
     */
    void start(double now, int32_t mood, uint32_t seed, const DreamSettings& settings) noexcept;
    /** Fades out over `seconds`, then stops by itself. */
    void end(double seconds) noexcept;
    /** Stops at once, releasing every note. */
    void stop(Sink& sink) noexcept;
    /** One block. `now` is the engine's clock in seconds. */
    void tick(double now, const DreamSettings& settings, Sink& sink) noexcept;

    bool playing() const noexcept { return playing_; }
    bool ending() const noexcept { return ending_; }
    int32_t mood() const noexcept { return mood_; }
    const DreamMood& moodInfo() const noexcept;
    const DreamPlan& plan() const noexcept { return plan_; }
    double elapsed() const noexcept { return playing_ ? now_ - origin_ : 0.0; }
    /** 1 while playing, falling to 0 through an ending. */
    float level() const noexcept;
    /** Where a voice is in its circle, -1 left .. 1 right. */
    float pan(int32_t voice) const noexcept;
    /** The chord the pad holds, a bit per pitch class from C, and its root; false before the first. */
    bool chord(uint32_t& notes, int32_t& root) const noexcept;
    /** The notes of the mode in the current key, a bit per pitch class from C. */
    uint32_t scale() const noexcept;
    /** Home now, 0 (C) to 11: the key asked for, or a neighbour it has wandered to. */
    int32_t home() const noexcept { return key_; }
    /** How full the music is right now, 0..1: the density moved by the section. */
    float energy() const noexcept;
    /** The surroundings now, at their level in the fade. */
    AmbienceSettings ambience() const noexcept;
    /** True while the phrases rest for a section. */
    bool resting() const noexcept { return resting_; }
    /**
     * A key the player pressed (`on`) or let go of, at `now` on the engine's clock. What the dream
     * does with it depends on the listen flags of the next tick.
     */
    void hear(int32_t midi, float velocity, bool on, double now) noexcept;
    /** A voice's gain from making room for the player, 1 when it does not. */
    float room(int32_t voice) const noexcept;
    /** How full the lungs are in the mood's breath, 0 empty .. 1 full, or -1 in a mood without one. */
    float breath() const noexcept;
    /** A voice's gain from the breath: the pads and drone swell with it. 1 in a mood without one. */
    float breathGain(int32_t voice) const noexcept;
    /** True while the player is playing, or has just played. */
    bool hearing() const noexcept;
    /**
     * What is sounding now and what is due in the next `ahead` seconds, oldest first is not
     * promised. Notes of the loop round under way are exact; later rounds may yet change.
     * @return How many were written.
     */
    int32_t forecast(DreamEvent* out, int32_t capacity, double ahead) const noexcept;

private:
    static constexpr int32_t kMaxEvents = 128;
    static constexpr int32_t kNotes = 128;
    static constexpr int32_t kPhraseNotes = 6;
    static constexpr double kHearSeconds = 2.0;   ///< After the last key, the player is still playing.
    static constexpr double kEchoGap = 2.5;       ///< Silence that ends a phrase to echo.
    static constexpr float kRoomGain = 0.4f;      ///< About -8 dB.
    static constexpr int32_t kPadNotes = 4;
    static constexpr double kLookahead = 0.1;  ///< Seconds ahead events are worked out.

    enum class EventKind : uint8_t { On, Off };
    struct Event {
        double at = 0.0;
        uint32_t id = 0;
        float velocity = 0.0f;
        float length = 0.0f;  ///< Of an On; 0 for a held note.
        int16_t midi = 0;
        uint8_t voice = 0;
        EventKind kind = EventKind::On;
        bool yours = false;
    };

    struct PhraseNote {
        float offset = 0.0f;   ///< Seconds into the loop.
        int8_t degree = 0;     ///< Of the mode, counted up from the voice's octave.
        float velocity = 0.3f;
        float length = 5.0f;   ///< Seconds held.
        bool yours = false;    ///< The player's, until the loop changes it.
    };

    struct Loop {
        double length = 20.0, start = 0.0;  ///< Its length, and when the current time round began.
        int32_t cursor = 0;                 ///< The next note to play this time round.
        std::array<PhraseNote, kPhraseNotes> notes{};
        std::array<bool, kPhraseNotes> plays{};  ///< Decided as the round begins, so it can be shown ahead.
        int32_t count = 0;
        std::array<PhraseNote, kPhraseNotes> echo{};  ///< The player's phrase, from the next round.
        int32_t echoCount = 0;
    };

    uint32_t random() noexcept;
    float uniform() noexcept { return static_cast<float>(random() & 0xFFFFu) / 65535.0f; }

    uint32_t push(const Event& event) noexcept;
    uint32_t note(int32_t voice, int32_t midi, float velocity, double at, double length, bool yours = false) noexcept;
    void release(int32_t voice, int32_t midi, uint32_t id, double at) noexcept;
    void fire(double now, Sink& sink) noexcept;
    /** Drops the phrase and glint notes not yet sounded, so nothing of an old key sounds in a new one. */
    void dropPending(double from) noexcept;

    int32_t pitch(int32_t octave, int32_t degree) const noexcept;
    /** The seven steps in use: the scale chosen, or the mood's mode for this piece. */
    const std::array<int8_t, 7>& steps() const noexcept;
    /** Steps the phrases leave out, of the scale in use. */
    uint8_t skipSteps() const noexcept;
    /** A chord of the steps in use on `degree` in `key`: its pitch classes and root. */
    void chordOf(int32_t key, int32_t degree, uint32_t& notes, int32_t& root) const noexcept;
    /** Where a phrase note sounds: its degree, its descending form, and the pad it must not rub against. */
    int32_t phrasePitch(int32_t octave, const PhraseNote* notes, int32_t count, int32_t index) const noexcept;
    /** The note of the next glint, as `glint` will play it. */
    int32_t glintPitch(int32_t octave) const noexcept;
    /** One stroke of the mood's cycle on a Rhythm voice. */
    void stroke(int32_t voice, double at) noexcept;
    /** A phrase note's degree, moved up past a step the mood leaves out. The player's stay as played. */
    int32_t phraseDegree(int32_t degree, bool yours) const noexcept;
    int32_t avoidClash(int32_t midi) const noexcept;
    void beginSection(double at) noexcept;
    void changeChord(double at) noexcept;
    void voicePad(int32_t voice, double at) noexcept;
    void hold(int32_t voice, const int32_t* midi, int32_t count, float velocity, double at, double overlap) noexcept;
    void holdDrone(int32_t voice, double at) noexcept;
    void writePhrase(Loop& loop) noexcept;
    void playNote(int32_t voice, const Loop& loop, int32_t index, double at) noexcept;
    void evolve(Loop& loop) noexcept;
    /** Decides which notes of a loop's coming round are played. */
    void roll(Loop& loop) noexcept;
    int32_t pickChord(int32_t from) noexcept;
    void glint(int32_t voice, double at) noexcept;
    /** Begins a loop's next time round: the player's phrase if one waits, else a little change. */
    void nextRound(Loop& loop) noexcept;
    /** The player's held keys as a chord of the mode, or -1 if they make none. */
    int32_t heldDegree() const noexcept;
    /** Puts the phrase just heard into the loop that comes round soonest. */
    void echoPhrase(double now) noexcept;
    /** The loops heard at this energy. */
    int32_t heardLoops() const noexcept;
    /** Answers the player: makes room, waits, follows a chord, and echoes a phrase. */
    void listen(double now, double dt, double horizon) noexcept;

    bool playing_ = false, ending_ = false;
    int32_t mood_ = 0;
    DreamPlan plan_{};
    double origin_ = 0.0, now_ = 0.0, endAt_ = 0.0, endLength_ = 1.0;
    DreamSettings settings_{};

    // The piece's shape over minutes.
    double sectionEnds_ = 0.0;
    int32_t sections_ = 0;
    float energy_ = 0.2f, energyTarget_ = 0.4f;
    bool resting_ = false;
    int32_t lift_ = 0;     ///< Octaves the phrases are moved for a section.
    int32_t wander_ = 0;   ///< Semitones home has moved from the key asked for.

    int32_t key_ = 0;
    int32_t scale_ = 0;    ///< The scale chosen, taken up at a chord as a key is.
    double nextStroke_ = 0.0;  ///< When the cycle's next stroke is due.
    int32_t strokeIndex_ = 0;
    int32_t degree_ = -1;  ///< The chord's degree, or -1 before the first.
    int32_t nextDegree_ = 0;  ///< Chosen a chord ahead, so it can be shown coming.
    int32_t awayFromHome_ = 0;
    double chordStarted_ = 0.0, chordEnds_ = 0.0;
    uint32_t padClasses_ = 0;  ///< Pitch classes the pad holds, for keeping phrases off them by a semitone.
    std::array<std::array<int16_t, kPadNotes>, kVoices> held_{};  ///< Held by each pad or drone, -1 for none.
    std::array<std::array<uint32_t, kPadNotes>, kVoices> heldIds_{};
    std::array<std::array<double, kPadNotes>, kVoices> heldSince_{};
    int32_t droneKey_ = -1;
    std::array<Loop, kLoops> loops_{};
    double nextGlint_ = 0.0;
    int32_t nextGlintStep_ = 0;

    /** Notes lately played (phrases, glints and drum strokes), for drawing them as they ring. */
    struct Played {
        double at = -1e9;
        float length = 0.0f;
        int16_t midi = 0;
        uint8_t voice = 0;
        bool yours = false;
    };
    std::array<Played, 48> played_{};
    int32_t playedNext_ = 0;

    std::array<Event, kMaxEvents> events_{};
    int32_t eventCount_ = 0;
    uint32_t nextId_ = 1;
    std::array<std::array<uint32_t, kNotes>, kVoices> owner_{};  ///< Which note holds a key down, or 0.
    uint32_t random_ = 1;

    // The player at the keyboard.
    std::array<bool, kNotes> heard_{};  ///< Keys held down.
    int32_t heardCount_ = 0;
    double lastHeard_ = -1e9;           ///< The last key pressed.
    double followAt_ = -1.0;            ///< When to read the held keys as a chord, or -1.
    float room_ = 1.0f;
    struct Heard {
        double at = 0.0, off = -1.0;
        float velocity = 0.0f;
        int16_t midi = 0;
    };
    std::array<Heard, kPhraseNotes> phrase_{};  ///< The phrase being played, for echoing.
    int32_t phraseCount_ = 0;
};

}  // namespace hk

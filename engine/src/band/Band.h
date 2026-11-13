/**
 * @file Band.h
 * @brief A backing band: one guitarist and one bass player, reading a chart.
 *
 * It is a player, not a sequencer. There are no tracks to fill in: it is told a style and a chart,
 * and each pass comes out a little different, the way a real rhythm section does. A left hand can
 * take over the chords at any time.
 *
 * Each step is worked out a moment before it is due, and a chord held by the left hand counts from
 * the next step, so the band follows within a beat and a change of style waits for the next bar.
 * Everything runs on the audio thread with fixed storage. Notes go out through a Sink to two parts
 * of the engine that the keyboard does not reach, so changing the sound you play on leaves the band
 * alone.
 */
#pragma once

#include <array>
#include <cstdint>

#include "band/BandChart.h"
#include "band/BandLead.h"
#include "band/BandStyles.h"
#include "band/CompLesson.h"
#include "instruments/Instrument.h"

namespace hk {

struct BandSettings {
    int32_t style = 0;
    float swing = -1.0f;      ///< 0.5..0.75, or negative for the style's own.
    float busy = 0.5f;        ///< 0 plays the sparse patterns, 1 the busy ones.
    float feel = 0.5f;        ///< How far timing and touch stray from exact.
    bool followLeftHand = false;
    int32_t splitMidi = 59;   ///< Under Follow, the keys up to here steer the band.
    uint32_t muted = 0;       ///< A bit per player, so you can take that part yourself.
    int32_t loopFirst = -1, loopLast = -1;  ///< Bars of the chart to go round, or -1 for all of it.
    int32_t countIn = 0;      ///< Bars of clicks before the first.
    int32_t choruses = 0;     ///< Times through the chart before it ends itself, or 0 to go on.
    CompVoicing compVoicing = CompVoicing::Off;  ///< A comping lesson: the pianist plays it, or you do.
    CompRhythm compRhythm = CompRhythm::OnTheChange;
    int32_t intro = 0;        ///< 0 straight in, 1 the chart's last four bars first.
    int32_t ending = 0;       ///< 0 the home chord, 1 a tag: the last four bars twice more, then it.
    /**
     * A soloist on the keys part: the head on the first time round (and the last, with Choruses
     * set), solos between, the head's last bars in a tag. Off, the band plays exactly as before.
     */
    LeadMode lead = LeadMode::Off;
    uint32_t seed = 1;        ///< Picks the tune and the solos; the same seed plays the same ones.
};

/** Where a comping lesson has got to, for drawing it. */
struct CompState {
    double position = 0.0;     ///< Now, in the band's beats.
    double barStart = 0.0;     ///< Where the bar `position` is in began.
    int32_t beatsPerBar = 4;
    float tempo = 0.0f;        ///< Beats per minute.
    CompScore score, lastScore;
};

class Band {
public:
    static constexpr int32_t kGuitar = 0, kBass = 1, kDrums = 2, kKeys = 3, kPlayers = 4;

    /** Where the notes go. Notes are MIDI numbers. */
    class Sink {
    public:
        virtual void noteOn(int32_t player, int32_t midi, float velocity) noexcept = 0;
        virtual void noteOff(int32_t player, int32_t midi) noexcept = 0;

    protected:
        ~Sink() = default;
    };

    /** Starts from the top of the chart, with `beat` as the first downbeat. */
    void start(double beat) noexcept;
    /** Plays a last chord at the next bar, and stops. */
    void end() noexcept { if (playing_) endWanted_ = true; }
    /** Stops now. */
    void stop(Sink& sink) noexcept;

    /** One block. `beat` is the shared clock and `tempo` its speed in beats per minute. */
    void tick(double beat, float tempo, const BandChart* chart, const BandSettings& settings, Sink& sink) noexcept;

    /** A key below the split went down or up. */
    void leftHand(int32_t key, bool down, const BandSettings& settings) noexcept;
    /** Hands the chords back to the chart. */
    void forgetLeftHand() noexcept;
    /** A key of the player's went down or up at `beat` on the shared clock, for a comping lesson. */
    void hearComp(int32_t midi, bool down, double beat) noexcept;
    /** Every key of the player's let go. */
    void releaseCompKeys() noexcept { lesson_.releaseKeys(); }
    /**
     * A comping lesson's hits from a little behind `beat` to `ahead` beats on, oldest first, and
     * where the band is. Returns how many were written.
     */
    int32_t compHits(double beat, double ahead, CompHit* out, int32_t capacity, CompState& state) const noexcept;

    bool playing() const noexcept { return playing_; }
    /** Heading for its last chord, a tag on the way included. */
    bool ending() const noexcept { return endWanted_ || ending_ || tagging_; }
    /** The chart bar and the beat of it now sounding, for showing where the band is. */
    int32_t bar() const noexcept { return shownBar_; }
    int32_t beat() const noexcept { return shownBeat_; }
    int32_t slot() const noexcept { return slot_; }
    /**
     * Times round the chart. Unlike the bar and the beat this is the band's own count, which moves
     * on as soon as the last bar's steps are worked out, up to a step before the bar line: the app
     * changes key or tempo for the next time round when it does, and needs that long to do it.
     */
    int32_t pass() const noexcept { return pass_; }
    bool countingIn() const noexcept { return shownCounting_; }
    /**
     * The chord being played, for showing on the keys. Before the first chord, such as in a
     * count-in, it is the chart's first. False if there is nothing to show.
     */
    bool shownChord(BandChord& out) const noexcept {
        if (!playing_) return false;
        if (chordSet_) {
            out = chord_;
            return true;
        }
        if (chart_ == nullptr || chart_->count == 0) return false;
        out = leftSet_ ? leftChord_ : chart_->slots[0].chord;
        return true;
    }

private:
    static constexpr int32_t kMaxEvents = 384;
    /** Times round the chart between heads, with no Choruses set: a head, then three of solos. */
    static constexpr int32_t kHeadEvery = 4;
    static constexpr double kLookahead = 0.12;  ///< Beats ahead a step is worked out, so it can land early.
    static constexpr int32_t kNotes = 128;

    enum class EventKind : uint8_t { On, Off, ReleaseAll };
    struct Event {
        double at = 0.0;
        uint32_t id = 0;
        float velocity = 0.0f;
        int16_t midi = 0;
        uint8_t player = 0;
        EventKind kind = EventKind::On;
    };

    uint32_t random() noexcept;
    float uniform() noexcept { return static_cast<float>(random() & 0xFFFFu) / 65535.0f; }
    /** A pattern from `patterns`, leaning to the busy end as Busy rises. */
    const char* pick(std::span<const char* const> patterns) noexcept;
    /** Moves `cursor` to its next bar, and returns the characters of that bar. */
    static int32_t nextBar(const char*& cursor, const char*& bar) noexcept;

    void beginBar() noexcept;
    void playStep() noexcept;
    void endBar() noexcept;
    double stepTime(int32_t step) const noexcept;
    double late() noexcept;
    void currentChords(float through, BandChord& chord, BandChord& next, double& beatsLeft) noexcept;

    void push(const Event& event) noexcept;
    void note(int32_t player, int32_t midi, float velocity, double at, double length) noexcept;
    void releaseGuitar(double at) noexcept;
    void comp(char token, double at, double nextHit) noexcept;
    void strum(double at, int32_t first, int32_t last, bool down, float velocity, float spreadMs, double length) noexcept;
    void pluck(int32_t string, double at, float velocity) noexcept;
    void bassPattern(char token, double at, double length, const BandChord& chord, const BandChord& next) noexcept;
    void walk(double at, const BandChord& chord, const BandChord& next, double beatsLeft, bool chordChanged) noexcept;
    void drummer(double at, double length) noexcept;
    void drumFill(double at) noexcept;
    void piano(char token, double at, double nextHit) noexcept;
    void voicePiano(const BandChord& chord) noexcept;
    bool hears(int32_t player) const noexcept { return (settings_.muted >> player & 1u) == 0; }
    bool leadOn() const noexcept {
        return settings_.lead > LeadMode::Off && settings_.lead < LeadMode::Count && !lessonOn();
    }
    /** What the lead does in the bar now being worked out, and its notes for it. */
    void planLead() noexcept;
    /** The left hand under the lead: a shell on the pianist's hit, or on a chord's first beat. */
    void leadShell(const BandChord& chord, double at, double length, float velocity) noexcept;
    int32_t nearestBass(int32_t pitchClass, int32_t target) const noexcept;
    void fire(double position, Sink& sink) noexcept;
    /**
     * The loop's first and last bars, as bars the chart has: all of it with no loop. A loop set for a
     * longer chart is brought inside this one, and one that ends before it begins is its first bar
     * alone. Everything that asks where the loop is asks here, so no two of them can disagree.
     */
    void loopBars(int32_t& first, int32_t& last) const noexcept;
    /**
     * The bar after `bar`, going round the loop or the chart. `round` is set if that begins a new
     * time round. endBar moves the band by this and a lesson plans ahead by it, so the two agree on
     * where the next bar is and on which time round it belongs to.
     */
    int32_t followingBar(int32_t bar, bool& round) const noexcept;
    bool lessonOn() const noexcept {
        return settings_.compVoicing > CompVoicing::Off && settings_.compVoicing < CompVoicing::Count;
    }
    /** The chords of a chart bar: what is playing at its start, then each that starts in it. */
    int32_t chordsOfBar(int32_t chartBar, std::span<CompChange> out) const noexcept;
    double lessonSwing() const noexcept;
    /** Plans the lesson again from the next hit not yet due. */
    void replanLesson() noexcept;
    /** Plans bars until the plan reaches `until`. */
    void planLesson(double until) noexcept;
    void playLesson(double position) noexcept;

    const BandStyle* style_ = nullptr;
    const BandChart* chart_ = nullptr;
    BandSettings settings_{};
    float tempo_ = 120.0f;
    bool playing_ = false, endWanted_ = false, ending_ = false;

    double origin_ = 0.0, barStart_ = 0.0, endAt_ = 0.0;
    int32_t bar_ = 0, chartBar_ = 0, step_ = 0, shownBeat_ = 0, slot_ = 0;
    // The bar now sounding, for what is shown. barStart_, chartBar_ and countLeft_ are the players'
    // own and run ahead of it: they move to the next bar as soon as the last step of this one is
    // worked out, which with eighths is half a beat before the bar is over.
    double soundingStart_ = 0.0;
    int32_t soundingBeats_ = 4, shownBar_ = 0;
    bool shownCounting_ = false;

    const char* compCursor_ = nullptr;
    const char* bassCursor_ = nullptr;
    const char* compBar_ = nullptr;
    const char* bassBar_ = nullptr;
    int32_t compLength_ = 0, bassLength_ = 0;

    BandChord chord_{};
    bool chordSet_ = false;
    GuitarVoicing voicing_{};
    int32_t handFret_ = 5;
    int32_t lastBass_ = 36, walkDirection_ = 1;
    const DrumBar* drumBar_ = nullptr;
    const char* keysCursor_ = nullptr;
    const char* keysBar_ = nullptr;
    int32_t keysLength_ = 0;
    std::array<int32_t, 4> pianoNotes_{};
    int32_t pianoCentre_ = 60;
    int32_t pass_ = 0, countLeft_ = 0;
    /**
     * Intro and tag. An intro plays the chart's last four bars before its first, and is not a time
     * round. A tag plays the last four bars again `kTagRepeats` times before the home chord. Both
     * need a chart of eight bars or more, and stay out of a lesson and a loop of marked bars, whose
     * plans count on `followingBar` alone.
     */
    static constexpr int32_t kArrangedBars = 4, kTagRepeats = 2;
    bool arranges() const noexcept {
        return !lessonOn() && settings_.loopFirst < 0 && chart_ != nullptr && chart_->bars >= 2 * kArrangedBars;
    }
    int32_t introLeft_ = 0, tagsLeft_ = 0;
    bool tagging_ = false;
    bool tagBars_ = false;  ///< In the tag's bars themselves, not the time round finished before them.
    bool crashNext_ = false;
    bool startPending_ = false;

    std::array<bool, kNumKeys> leftHeld_{};
    BandChord leftChord_{};
    bool leftSet_ = false;

    std::array<Event, kMaxEvents> events_{};
    int32_t eventCount_ = 0;
    uint32_t nextId_ = 1;
    std::array<std::array<uint32_t, kNotes>, kPlayers> owner_{};  ///< Which note holds a key down, or 0.
    uint32_t random_ = 0x2F6E2B1u;

    BandLead lead_;
    LeadSection leadSection_ = LeadSection::Rest;
    float guitarLevel_ = 1.0f;  ///< Under a soloist the guitar comps a little softer.
    std::array<LeadNote, BandLead::kMaxBarNotes> leadNotes_{};

    CompLesson lesson_;
    bool planning_ = false;   ///< The lesson has a plan.
    bool replan_ = false;     ///< Something it was planned with has changed.
    double planStart_ = 0.0;  ///< Where the next bar to plan begins.
    int32_t planBar_ = 0, planPass_ = 0;
    bool planFirst_ = true;   ///< Nothing has been pushed into the next bar to plan.
    // What the plan was made with: a change to any of them plans it again.
    const BandChart* planChart_ = nullptr;
    CompVoicing planVoicing_ = CompVoicing::Off;
    CompRhythm planRhythm_ = CompRhythm::OnTheChange;
    int32_t planLoopFirst_ = -1, planLoopLast_ = -1;
    double planSwing_ = 0.5;
};

}  // namespace hk

/**
 * @file CompLesson.h
 * @brief Learning to comp: what to play on each chord, when, and how it went.
 *
 * A lesson is a way of voicing the chords and a rhythm to play them in. The voicings are the ones
 * jazz teachers start with, in the order they are learnt: shells (root, third and seventh), guide
 * tones (the third and seventh alone, the two notes that say what a chord is), three notes, and
 * four-note rootless voicings; triads serve the plainer styles. Each chord takes the voicing that
 * moves least from the one before, so the hand stays where it is and one or two fingers step. That
 * is most of what makes comping sound right, and the hardest part to work out for yourself.
 *
 * The band plans its hits a couple of bars ahead, so the app can show them falling onto the keys
 * before they are due. In Show Me the band's pianist plays exactly what was planned, so what you
 * see is what you hear. In Your Turn it stays out and your keys are judged: the notes, and how
 * near the time.
 *
 * Everything runs on the audio thread, with fixed storage and no random draws, so a band that
 * teaches plays the same as one that does not.
 */
#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "band/BandChart.h"

namespace hk {

enum class CompVoicing : int32_t { Off, Shells, GuideTones, ThreeNote, Rootless, Triads, Count };
enum class CompRhythm : int32_t { OnTheChange, Charleston, Anticipate, TwoAndFour, Count };

/** How a hit went. */
enum class CompGrade : int32_t {
    Coming,      ///< Not yet judged.
    Right,       ///< The keys shown, and nothing outside the chord.
    RightNotes,  ///< The notes shown, in another octave or order.
    Close,       ///< One note missing or one wrong.
    Wrong,
    Missed,      ///< Your turn, and nothing was played.
    Passed,      ///< The band played it and you did not join in: not counted.
};

/** A voicing: up to four MIDI notes, lowest first. */
struct CompVoice {
    std::array<int8_t, 4> notes{};
    int32_t count = 0;

    bool contains(int32_t midi) const noexcept {
        for (int32_t i = 0; i < count; ++i) {
            if (notes[static_cast<size_t>(i)] == midi) return true;
        }
        return false;
    }
};

/**
 * Voices `chord` the way `voicing` says, moving as little as it can from `previous` (none when its
 * count is 0), within the register a left hand comps in.
 */
CompVoice voiceComp(const BandChord& chord, CompVoicing voicing, const CompVoice& previous) noexcept;

/**
 * Voices every chord of `chart` as a lesson first plays it, so they can be learnt before Play.
 * The walk starts with the chord sounding at `firstBar` (where the band starts: the top, or a
 * loop's first bar), goes on to the end and then round from the top; `out[s]` is slot s's voicing.
 * The band voices a chord the same way each time it comes back, so one walk is what it plays.
 */
void voiceChart(const BandChart& chart, CompVoicing voicing, int32_t firstBar, std::span<CompVoice> out) noexcept;

/** A chord in a bar, for planning. */
struct CompChange {
    BandChord chord;
    double at = 0.0;     ///< Beats from the start of the bar.
    int32_t slot = 0;    ///< The chart's slot, for its name.
    bool fresh = false;  ///< It starts here, rather than going on from the bar before.
};

/** One hit of a lesson. Times are in the band's beats, from its first downbeat. */
struct CompHit {
    double at = 0.0;        ///< When it is due, swing included.
    double length = 0.0;    ///< Beats.
    double chordAt = 0.0;   ///< Where its chord begins, which with a push is after the hit.
    CompVoice voice;
    BandChord chord;
    std::array<char, 16> name{};  ///< The chord as the chart prints it.
    float velocity = 0.5f;
    int32_t pass = 0;       ///< Times round the chart before it.
    bool pushed = false;    ///< Played half a beat ahead of its chord.
    bool fresh = false;     ///< The first hit of a new chord.
    bool sent = false;      ///< Its time has come: the band played it, or let you.
    CompGrade grade = CompGrade::Coming;
    float timingMs = 0.0f;  ///< Your first key against when it was due; negative is early.
    double onset = -1.0;    ///< When your first key for it went down, or -1.
    std::array<int8_t, 6> played{};  ///< Keys you struck for it.
    int32_t playedCount = 0;
};

/** How a time round went. */
struct CompScore {
    int32_t judged = 0;  ///< Hits that were yours to play.
    int32_t right = 0;   ///< Played with the right notes.
    int32_t onTime = 0;  ///< Played within kOnTimeMs.
};

class CompLesson {
public:
    static constexpr int32_t kHits = 64;
    static constexpr float kOnTimeMs = 70.0f;

    /** Forgets everything: a new start, or the lesson switched off. */
    void reset() noexcept;
    /**
     * Forgets every hit not yet due from `from` on, so the bars from there can be planned again.
     * One still to come before `from` stays: it is in a bar that will not be planned again, which
     * the band has already worked out, so forgetting it would leave it neither shown nor played.
     */
    void dropUnsent(double from) noexcept;
    /** Where the last hit sent was due, or a long way back if none was. */
    double lastSentAt() const noexcept;

    /**
     * Plans one bar starting at `barStart`, with `changes` the chords in it (the first at 0) and
     * `next` the first chord of the bar after, which a push reaches for. `first` is true for a bar
     * with nothing pushed into it. `swing` is where an off-beat falls, 0.5 for straight.
     */
    void planBar(double barStart, int32_t beats, std::span<const CompChange> changes, const CompChange& next,
                 const BandChart& chart, CompVoicing voicing, CompRhythm rhythm, double swing, int32_t pass,
                 bool first) noexcept;
    /** The last chord, held. */
    void planEnding(double at, double length, const BandChord& chord, const char* name, CompVoicing voicing,
                    int32_t pass) noexcept;

    /** Hands each hit due by `until` to `play` once, and marks it sent. */
    template <typename Play>
    void due(double until, Play&& play) noexcept {
        for (int32_t i = 0; i < count_; ++i) {
            CompHit& hit = hits_[static_cast<size_t>(i)];
            if (hit.sent || hit.at > until) continue;
            hit.sent = true;
            play(static_cast<const CompHit&>(hit));
        }
        if (until > sentUntil_) sentUntil_ = until;
    }

    /** A key went down or up at `position` (band beats). */
    void hear(int32_t midi, bool down, double position, double beatSeconds) noexcept;
    /** Lets go of every key, as All Notes Off does. */
    void releaseKeys() noexcept { held_.fill(false); }
    /**
     * Judges the hits whose time has gone by. With `yourTurn` a hit left unplayed was missed;
     * otherwise the band played it and it is not counted.
     */
    void judge(double position, double beatSeconds, bool yourTurn) noexcept;

    int32_t count() const noexcept { return count_; }
    const CompHit& hit(int32_t index) const noexcept { return hits_[static_cast<size_t>(index)]; }
    /** This time round, so far. */
    const CompScore& score() const noexcept { return score_; }
    /** The time round before. */
    const CompScore& lastScore() const noexcept { return lastScore_; }

private:
    void add(const CompHit& hit) noexcept;
    void grade(CompHit& hit) const noexcept;
    void tally(const CompHit& hit) noexcept;

    std::array<CompHit, kHits> hits_{};
    int32_t count_ = 0;
    CompVoice last_{};             ///< The voicing planned last, which the next moves from.
    double lastChordAt_ = -1e9;    ///< Where the chord planned last began.
    double sentUntil_ = -1e9;      ///< Hits due up to here have been handed out.
    std::array<bool, 128> held_{};
    CompScore score_{}, lastScore_{};
    int32_t scorePass_ = -1;
};

}  // namespace hk

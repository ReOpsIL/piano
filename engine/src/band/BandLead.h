/**
 * @file BandLead.h
 * @brief The band's soloist: a tune of its own over the chart, and solos between its heads.
 *
 * A small group plays a tune, then takes solos over its changes, then plays the tune again. The
 * lead does that on the band's keys part, so whatever sound that part has (a piano, vibes, an
 * organ, a guitar) is the soloist.
 *
 * - **The head** is written once per chart and seed, and is the same every time it comes round, so
 *   it is heard as a tune. It is built the way a songwriter builds one: a one-bar motif, repeated,
 *   moved up or down a step (a sequence) and varied, in phrases that end on a long note and
 *   breathe. Phrases over the same chords as an earlier phrase play it again, which gives a chart in
 *   AABA form an AABA tune. A melody is stored as heights in steps of the scale above an anchor, so
 *   the same motif fits each chord it meets; long notes and notes on strong beats land on a tone of
 *   the chord.
 * - **The solos** are made as they go: phrases of a few beats with rests between them, lines that
 *   step through the chord's scale and land on chord tones on strong beats, a chromatic approach
 *   into a new chord in jazz, now and then a phrase that answers the last one with its rhythm and
 *   shape. They grow busier over the choruses, never past what Busy allows.
 *
 * Everything here is fixed storage and bounded work, planned a bar at a time on the audio thread.
 * The head draws its random numbers from a stream of its own, seeded from the chart's shape and the
 * seed, so it does not depend on what the solos drew before it.
 */
#pragma once

#include <array>
#include <cstdint>
#include <span>

#include "band/BandChart.h"
#include "band/BandStyles.h"

namespace hk {

/** Who plays the tune, on the band's keys part. */
enum class LeadMode : int32_t {
    Off,       ///< The keys comp, as they always have.
    TwoHands,  ///< A pianist: the right hand plays the tune and the solos, the left comps in shells.
    Line,      ///< One line and nothing under it, as vibes, a guitar or a horn would play.
    Count
};

/** What the lead does with a bar. */
enum class LeadSection : uint8_t { Rest, Head, Solo };

/** One note of the lead, in the band's beats. */
struct LeadNote {
    double at = 0.0;
    double length = 0.0;
    int32_t midi = 60;
    float velocity = 0.5f;
};

/** The bar the lead is asked to plan, and what it is for. */
struct LeadBar {
    double start = 0.0;        ///< Its first beat, on the band's clock.
    int32_t chartBar = 0;
    LeadSection section = LeadSection::Rest;
    int32_t soloChorus = 0;    ///< Times round in this stretch of solos, from 0.
    double swing = 0.5;        ///< Where an off-beat eighth falls, in beats.
    float busy = 0.5f;
    float feel = 0.5f;
    float tempo = 120.0f;
    const BandChord* held = nullptr;  ///< A chord held by the player's left hand, in place of the chart's.
};

class BandLead {
public:
    static constexpr int32_t kMaxBarNotes = 32;

    /** Forgets everything, for a new start. The seed picks the tune and the solos. */
    void reset(uint32_t seed, LeadMode mode) noexcept;

    /** Plans one bar into `out`. Returns how many notes were written. */
    int32_t planBar(const LeadBar& bar, const BandStyle& style, const BandChart& chart, std::span<LeadNote> out) noexcept;

    /** The last note, on the home chord the band ends on. */
    int32_t finish(const BandChord& home, double at, double length, std::span<LeadNote> out) noexcept;

    /**
     * A left hand's chord under the tune: the third and seventh (a triad in plain styles), between
     * B flat 2 and B 3, moving as little as it can. Returns how many notes.
     */
    int32_t shell(const BandChord& chord, const BandStyle& style, std::array<int32_t, 3>& notes) noexcept;

    LeadMode mode() const noexcept { return mode_; }

    /** The lowest and highest notes the lead plays, for the mode it was reset with. */
    int32_t lowest() const noexcept { return lo_; }
    int32_t highest() const noexcept { return hi_; }

private:
    enum class Idiom : uint8_t { Jazz, Blues, Latin, Plain };

    struct Rng {
        uint32_t state = 1;
        uint32_t next() noexcept {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        }
        float uniform() noexcept { return static_cast<float>(next() & 0xFFFFu) / 65535.0f; }
        int32_t below(int32_t n) noexcept { return n > 0 ? static_cast<int32_t>(next() % static_cast<uint32_t>(n)) : 0; }
        void seed(uint32_t s) noexcept { state = s != 0 ? s : 0x6D2B79F5u; }
    };

    static constexpr int32_t kMaxUnits = 24;                    ///< Units in a bar: 7 beats of triplets, and room.
    static constexpr int32_t kMaxPhraseBars = 4;
    static constexpr int32_t kMaxPhraseUnits = kMaxUnits * kMaxPhraseBars;
    static constexpr int32_t kMaxPhrases = 16;
    static constexpr int32_t kQueue = 128;

    /** One phrase of the head: a rhythm ('x' a note, '.' it sounds on, '_' silence) and heights. */
    struct Shape {
        std::array<char, kMaxPhraseUnits> rhythm{};
        std::array<int8_t, kMaxPhraseUnits> height{};
        int32_t length = 0;
    };

    /** A unit of the solo still to play. */
    struct Unit {
        char c = '_';
        int8_t step = 0;     ///< An interval replayed from the remembered motif, or a marker (BandLead.cpp).
        int8_t record = -1;  ///< Which note of a motif being remembered, or -1.
        bool arpeggio = false;
    };

    // ---- Shared helpers.
    double unitBeat(int32_t unit) const noexcept;
    uint32_t scaleOf(const BandChord& chord) const noexcept;
    uint32_t tonesOf(const BandChord& chord) const noexcept;
    static BandChord chordAt(const BandChart& chart, int32_t bar, float through) noexcept;
    BandChord chordIn(const LeadBar& bar, const BandChart& chart, int32_t unit) const noexcept;
    /** One beat of rhythm into `out`. Returns whether a note sounds at its end. */
    bool beatCell(char* out, Rng& rng, float rho, float sigma, bool sounding, bool downbeat) const noexcept;
    float touch(float velocity) noexcept;
    double late(const LeadBar& bar) noexcept;
    void setGrid(const BandStyle& style, double swing) noexcept;

    // ---- The head.
    uint32_t signatureOf(const BandChart& chart) const noexcept;
    bool samePhrase(const BandChart& chart, int32_t a, int32_t b) const noexcept;
    void buildHead(const BandChart& chart, float busy, float tempo) noexcept;
    void writeBar(Shape& shape, int32_t at, char role, bool final, int32_t& h, bool& sounding, int32_t arc, int32_t shift,
                  float rho) noexcept;
    int32_t planHead(const LeadBar& bar, const BandChart& chart, std::span<LeadNote> out) noexcept;

    // ---- The solos.
    void generatePhrase(float intensity, float tempo) noexcept;
    int32_t planSolo(const LeadBar& bar, const BandChart& chart, std::span<LeadNote> out) noexcept;
    const Unit& peek(int32_t i) const noexcept { return queue_[static_cast<size_t>((qHead_ + i) % kQueue)]; }
    void append(char c, int8_t step, int8_t record, bool arpeggio) noexcept;

    LeadMode mode_ = LeadMode::Off;
    Idiom idiom_ = Idiom::Plain;
    uint32_t seed_ = 1;
    Rng head_, solo_, touch_;
    int32_t lo_ = 60, hi_ = 84, centre_ = 70;
    int32_t home_ = 0;

    // The grid of the style now playing: eighths (2 a beat) or triplets (3).
    int32_t beats_ = 4, units_ = 2;
    double swing_ = 0.5;
    float sigma_ = 0.3f, chromatic_ = 0.0f;

    // The head, built when a chart's first head starts.
    bool built_ = false;
    uint32_t signature_ = 0;
    int32_t phraseBars_ = 4, phrases_ = 1, builtBeats_ = 0, builtUnits_ = 0;
    std::array<Shape, kMaxPhrases> shapes_{};
    std::array<int8_t, kMaxPhrases> source_{};
    std::array<int32_t, kMaxPhrases> anchor_{};
    std::array<char, kMaxUnits> motif_{};
    std::array<int8_t, kMaxUnits> motifHeight_{};
    int32_t headPitch_ = 70;   ///< The head's last note, before it is folded into the register.
    int32_t headCentre_ = 70;  ///< Home's note nearest the middle of the register.

    // The solos.
    std::array<Unit, kQueue> queue_{};
    int32_t qHead_ = 0, qCount_ = 0, qEnd_ = 0;  ///< qEnd_: the unit of the bar the next appended unit falls on.
    LeadSection last_ = LeadSection::Rest;
    int32_t pitch_ = 70, dir_ = 1, target_ = -1;
    int32_t lastPitch_ = 70;  ///< The last note the lead played, head or solo.
    // The motif a later phrase may answer: the first two beats of a phrase, rhythm and intervals.
    // It is recorded as it is played, and only a whole one is answered.
    std::array<char, 2 * 3> memoryRhythm_{}, pendingRhythm_{};
    std::array<int8_t, 2 * 3> memoryStep_{}, pendingStep_{};
    int32_t memoryUnits_ = 0, memoryNotes_ = 0, pendingUnits_ = 0, pendingNotes_ = 0;
    bool memoryValid_ = false, recording_ = false;

    int32_t shellCentre_ = 54;
};

}  // namespace hk

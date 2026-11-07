/**
 * @file BandStyles.cpp
 * @brief The tables of styles and progressions.
 */
#include "band/BandStyles.h"

#include <array>

namespace hk {
namespace {

using Patterns = std::array<const char*, 1>;

// ---- Jazz ---------------------------------------------------------------------------------------

/** The Charleston and its neighbours: short chords that leave room for the soloist. */
constexpr auto kSwingComp = std::to_array<const char*>({
    "C.......|...c....", "C..c....", "..C...c.|C.......", "...c..C.|.c..C...", "C..c..C.|..c.C..c",
});
constexpr auto kFourToBar = std::to_array<const char*>({"c.C.c.C.", "C.C.C.C.", "c.C.c.Cc"});
constexpr auto kBallad = std::to_array<const char*>({"C.......", "C.....c.", "C...c...|c.......", "C..c..c."});
constexpr auto kBalladBass = std::to_array<const char*>({"R...F...", "R...L...", "R...5.a."});
constexpr auto kWaltz = std::to_array<const char*>({"C.....", "C...c.", "C..c..|..c...", "c.C.c."});
constexpr auto kBossa = std::to_array<const char*>({"C.c..c.c|..c..c..", "C..c..c.|.c..c...", "C.c..c.c|.c..c.c."});
constexpr auto kBossaBass = std::to_array<const char*>({"R..RF..F", "R..RL..L"});
constexpr auto kPompe = std::to_array<const char*>({"T.X.A.X.", "T.X.A.Xx", "TxX.AxX."});
constexpr auto kHotBass = std::to_array<const char*>({"R...F...", "R...L...", "R...F.a."});

// ---- Blues --------------------------------------------------------------------------------------

constexpr auto kSlowBlues = std::to_array<const char*>({"T32T32T32T32", "T32132T32132", "P32132T23123"});
constexpr auto kSlowBass = std::to_array<const char*>({"R.....F.....", "R.....F..6..", "R..R..F..7.."});
constexpr auto kBoogie = std::to_array<const char*>({"eeffeeff", "eeffggff", "eeffggfg"});
constexpr auto kBoogieBass = std::to_array<const char*>({"R.R.R.R.", "R.3.5.6.", "R3567653"});
constexpr auto kTexas = std::to_array<const char*>({"..X...X.", "..X.x.X.", "x.X.x.X.", "..X.x.Xx"});
constexpr auto kDelta = std::to_array<const char*>({"T.2.A.3.", "T.32A.23", "P.3.A32.|T.2.A123"});

// ---- Fingerstyle, folk and Spanish --------------------------------------------------------------

constexpr auto kTravis = std::to_array<const char*>({"T.3.A.2.", "T.32A.23", "P.3.A32.", "P32.A321"});
constexpr auto kArpBallad = std::to_array<const char*>({"T3212323", "T3213232", "P3212312"});
constexpr auto kFolkStrum = std::to_array<const char*>({"D...D...", "D.D.D.Du", "D.DU.UDU", "D.DU.UDu"});
constexpr auto kRumba = std::to_array<const char*>({"D.DUXUDU", "D.DUXuDu", "DuDUXUDU"});
constexpr auto kRumbaBass = std::to_array<const char*>({"R..R..F.", "R..F..R."});
constexpr auto kSpanishArp = std::to_array<const char*>({"P32132132", "T32132132", "T21321321"});
constexpr auto kSpanishWaltz = std::to_array<const char*>({"T.d.d.", "T.d.du", "T.d.A.|T.d.d."});
constexpr auto kPopStrum = std::to_array<const char*>({"D...D...", "D..uD.Du", "D.uuD.Du"});
constexpr auto kPopBass = std::to_array<const char*>({"R.......", "R.....R.", "R..R..F."});

constexpr auto kStyles = std::to_array<BandStyle>({
    {"Swing Comp", "Jazz", "Short chords around a walking bass, leaving room for you.",
     132, 4, 2, 0.64f, GripFamily::Jazz, 6, 0.55f, kSwingComp, BassLine::Walking, {}, "Spanish Cedar", "Upright Walking", "Jazz Blues"},
    {"Four to the Bar", "Jazz", "A chop on every beat, like a big band's rhythm guitar.",
     168, 4, 2, 0.62f, GripFamily::Shell, 4, 0.4f, kFourToBar, BassLine::Walking, {}, "Dolce Nylon", "Upright Walking", "Rhythm Changes"},
    {"Jazz Ballad", "Jazz", "Slow and open: long chords, and a bass in two.",
     66, 4, 2, 0.58f, GripFamily::Jazz, 14, 0, kBallad, BassLine::Pattern, kBalladBass, "Dolce Nylon", "Ballad Upright", "ii-V-I"},
    {"Jazz Waltz", "Jazz", "Three to the bar, with a line walking under it.",
     150, 3, 2, 0.62f, GripFamily::Jazz, 6, 0.55f, kWaltz, BassLine::Walking, {}, "Spanish Cedar", "Upright Walking", "Cycle of Fifths"},
    {"Bossa Nova", "Jazz", "Soft syncopated chords over a steady two-note bass.",
     130, 4, 2, 0.5f, GripFamily::Jazz, 3, 0.8f, kBossa, BassLine::Pattern, kBossaBass, "Bossa Nylon", "Gut String Bass", "Bossa Turnaround"},
    {"Hot Club", "Jazz", "Fast acoustic pulse: thumb on the beat, chop on the backbeat.",
     190, 4, 2, 0.56f, GripFamily::Jazz, 4, 0, kPompe, BassLine::Pattern, kHotBass, "Picked Nylon", "Bebop Upright", "Minor Blues"},

    {"Slow Blues", "Blues", "Twelve-eight triplets rolling over the changes.",
     62, 4, 3, 0.5f, GripFamily::Barre, 8, 0, kSlowBlues, BassLine::Pattern, kSlowBass, "Spanish Cedar", "Flatwound Electric", "12-Bar Blues"},
    {"Boogie Shuffle", "Blues", "The classic low riff: root and fifth rocking to the sixth.",
     122, 4, 2, 0.66f, GripFamily::Barre, 2, 0.42f, kBoogie, BassLine::Pattern, kBoogieBass, "Picked Nylon", "Fingered Electric", "12-Bar Blues"},
    {"Backbeat Shuffle", "Blues", "Chops on two and four, with the bass walking the changes.",
     126, 4, 2, 0.66f, GripFamily::Jazz, 3, 0, kTexas, BassLine::Walking, {}, "Picked Nylon", "Upright Walking", "Quick Change Blues"},
    {"Delta Fingerpick", "Blues", "Thumb keeps time while the fingers answer.",
     96, 4, 2, 0.62f, GripFamily::Open, 0, 0, kDelta, BassLine::None, {}, "Spanish Cedar", "Gut String Bass", "8-Bar Blues"},

    {"Travis Picking", "Folk & Spanish", "The thumb swings between two bass strings under a rolling melody.",
     104, 4, 2, 0.5f, GripFamily::Open, 0, 0, kTravis, BassLine::None, {}, "Spanish Spruce", "Gut String Bass", "Folk Changes"},
    {"Arpeggio Ballad", "Folk & Spanish", "Each chord unrolled across the strings.",
     72, 4, 2, 0.5f, GripFamily::Open, 0, 0, kArpBallad, BassLine::None, {}, "Concert Hall Guitar", "Ballad Upright", "Minor Ballad"},
    {"Folk Strum", "Folk & Spanish", "An open-chord strum that gets busier as you ask.",
     112, 4, 2, 0.5f, GripFamily::Open, 9, 0, kFolkStrum, BassLine::None, {}, "Strummed Spanish", "Gut String Bass", "Folk Changes"},
    {"Pop Strum", "Folk & Spanish", "Wide strums with a plain bass underneath.",
     84, 4, 2, 0.5f, GripFamily::Open, 12, 0, kPopStrum, BassLine::Pattern, kPopBass, "Strummed Spanish", "Fingered Electric", "Four Chords"},
    {"Rumba Flamenca", "Folk & Spanish", "Fast nail strums with a muted slap on the off-beat.",
     108, 4, 2, 0.5f, GripFamily::Open, 4, 0, kRumba, BassLine::Pattern, kRumbaBass, "Flamenco Nail", "Gut String Bass", "Andalusian Cadence"},
    {"Spanish Arpeggio", "Folk & Spanish", "Triplets across the top strings, with the bass on the beat.",
     66, 3, 3, 0.5f, GripFamily::Open, 0, 0, kSpanishArp, BassLine::None, {}, "Spanish Cedar", "Ballad Upright", "Spanish Minor"},
    {"Spanish Waltz", "Folk & Spanish", "Bass on one, chords on two and three.",
     132, 3, 2, 0.5f, GripFamily::Open, 7, 0, kSpanishWaltz, BassLine::None, {}, "Spanish Spruce", "Gut String Bass", "Spanish Minor"},
});

constexpr auto kProgressions = std::to_array<BandProgression>({
    {"12-Bar Blues", "Blues", "C7 | C7 | C7 | C7 | F7 | F7 | C7 | C7 | G7 | F7 | C7 | G7"},
    {"Quick Change Blues", "Blues", "C7 | F7 | C7 | C7 | F7 | F7 | C7 | C7 | G7 | F7 | C7 | G7"},
    {"Jazz Blues", "Blues", "C7 | F7 | C7 | Gm7 C7 | F7 | Fdim7 | C7 | Em7 A7 | Dm7 | G7 | C7 A7 | Dm7 G7"},
    {"Minor Blues", "Blues", "Cm7 | Cm7 | Cm7 | Cm7 | Fm7 | Fm7 | Cm7 | Cm7 | Ab7 | G7 | Cm7 | G7"},
    {"8-Bar Blues", "Blues", "C7 | G7 | F7 | F7 | C7 | G7 | C7 F7 | C7 G7"},

    {"ii-V-I", "Jazz", "Dm7 | G7 | Cmaj7 | Cmaj7"},
    {"Minor ii-V-i", "Jazz", "Dm7b5 | G7b9 | Cm7 | Cm7"},
    {"Turnaround", "Jazz", "Cmaj7 Am7 | Dm7 G7"},
    {"Cycle of Fifths", "Jazz", "Am7 | D7 | Gmaj7 | Cmaj7 | F#m7b5 | B7 | Em7 | Em7"},
    {"Rhythm Changes", "Jazz",
     "C6 Am7 | Dm7 G7 | Em7 A7 | Dm7 G7 | C6 C7 | F6 Fdim7 | C6 G7 | C6 | "
     "C6 Am7 | Dm7 G7 | Em7 A7 | Dm7 G7 | C6 C7 | F6 Fdim7 | C6 G7 | C6 | "
     "E7 | E7 | A7 | A7 | D7 | D7 | G7 | G7 | "
     "C6 Am7 | Dm7 G7 | Em7 A7 | Dm7 G7 | C6 C7 | F6 Fdim7 | C6 G7 | C6"},
    {"Modal Vamp", "Jazz", "Dm9 | Dm9 | Dm9 | Dm9 | Ebm9 | Ebm9 | Dm9 | Dm9"},
    {"Bossa Turnaround", "Jazz", "Am7 | D9 | Gmaj7 | E7b9"},

    {"Andalusian Cadence", "Folk & Spanish", "Am | G | F | E"},
    {"Spanish Minor", "Folk & Spanish", "Am | Dm | E7 | Am"},
    {"Folk Changes", "Folk & Spanish", "C | F | G | C"},
    {"Four Chords", "Folk & Spanish", "C | G | Am | F"},
    {"Minor Ballad", "Folk & Spanish", "Am | F | C | G"},
    {"Canon", "Folk & Spanish", "C G | Am Em | F C | F G"},
});

}  // namespace

std::span<const BandStyle> bandStyles() noexcept { return kStyles; }
std::span<const BandProgression> bandProgressions() noexcept { return kProgressions; }

}  // namespace hk

/**
 * @file BandStyles.cpp
 * @brief The tables of styles and of chord charts.
 *
 * Every chart here is a generic form, a traditional tune, or a piece long out of copyright worldwide.
 * Nothing is taken from any song book, and a chart must not name or reproduce a tune still in
 * copyright. Players add those themselves, as private charts of their own.
 */
#include "band/BandStyles.h"

#include <array>

#include "instruments/drums/DrumKit.h"

namespace hk {
namespace {

constexpr int32_t kRide = DrumKit::kRide, kHat = DrumKit::kHatClosed, kBrush = DrumKit::kSnare, kShake = DrumKit::kShaker;

// ---- Guitar and bass --------------------------------------------------------------------------

constexpr auto kSwingComp = std::to_array<const char*>({"C.......|...c....", "C..c....", "..C...c.|C.......", "...c..C.|.c..C...", "C..c..C.|..c.C..c"});
constexpr auto kFourToBar = std::to_array<const char*>({"c.C.c.C.", "C.C.C.C.", "c.C.c.Cc"});
constexpr auto kBallad = std::to_array<const char*>({"C.......", "C.....c.", "C...c...|c.......", "C..c..c."});
constexpr auto kBalladBass = std::to_array<const char*>({"R...F...", "R...L...", "R...5.a."});
constexpr auto kWaltz = std::to_array<const char*>({"C.....", "C...c.", "C..c..|..c...", "c.C.c."});
constexpr auto kBossa = std::to_array<const char*>({"C.c..c.c|..c..c..", "C..c..c.|.c..c...", "C.c..c.c|.c..c.c."});
constexpr auto kBossaBass = std::to_array<const char*>({"R..RF..F", "R..RL..L"});
constexpr auto kPompe = std::to_array<const char*>({"T.X.A.X.", "T.X.A.Xx", "TxX.AxX."});
constexpr auto kTwoBass = std::to_array<const char*>({"R...F...", "R...L...", "R...F.a."});
constexpr auto kModal = std::to_array<const char*>({"C.......|..c.....", "...C....|.c......", "C..c....|....c..."});

constexpr auto kSlowBlues = std::to_array<const char*>({"T32T32T32T32", "T32132T32132", "P32132T23123"});
constexpr auto kSlowBass = std::to_array<const char*>({"R.....F.....", "R.....F..6..", "R..R..F..7.."});
constexpr auto kBoogie = std::to_array<const char*>({"eeffeeff", "eeffggff", "eeffggfg"});
constexpr auto kBoogieBass = std::to_array<const char*>({"R.R.R.R.", "R.3.5.6.", "R3567653"});
constexpr auto kBackbeat = std::to_array<const char*>({"..X...X.", "..X.x.X.", "x.X.x.X.", "..X.x.Xx"});
constexpr auto kDelta = std::to_array<const char*>({"T.2.A.3.", "T.32A.23", "P.3.A32.|T.2.A123"});

constexpr auto kTravis = std::to_array<const char*>({"T.3.A.2.", "T.32A.23", "P.3.A32.", "P32.A321"});
constexpr auto kArpBallad = std::to_array<const char*>({"T3212323", "T3213232", "P3212312"});
constexpr auto kFolkStrum = std::to_array<const char*>({"D...D...", "D.D.D.Du", "D.DU.UDU", "D.DU.UDu"});
constexpr auto kBoomChick = std::to_array<const char*>({"T.d.A.d.", "T.d.A.du", "T.duA.du"});
constexpr auto kCountryBass = std::to_array<const char*>({"R...F...", "R...L...", "R...F.3."});
constexpr auto kRumba = std::to_array<const char*>({"D.DUXUDU", "D.DUXuDu", "DuDUXUDU"});
constexpr auto kRumbaBass = std::to_array<const char*>({"R..R..F.", "R..F..R."});
constexpr auto kSpanishArp = std::to_array<const char*>({"P32132132", "T32132132", "T21321321"});
constexpr auto kSpanishWaltz = std::to_array<const char*>({"T.d.d.", "T.d.du", "T.d.A.|T.d.d."});
constexpr auto kPopStrum = std::to_array<const char*>({"D...D...", "D..uD.Du", "D.uuD.Du"});
constexpr auto kPopBass = std::to_array<const char*>({"R.......", "R.....R.", "R..R..F."});

constexpr auto kRockRhythm = std::to_array<const char*>({"D...D...", "D.D.D.D.", "D.DUD.DU"});
constexpr auto kRockBass = std::to_array<const char*>({"R.R.R.R.", "RRRRRRRR", "R.R.R.RF"});
constexpr auto kPowerRiff = std::to_array<const char*>({"eeeeeeee", "eeffeeff", "eeffggee"});
constexpr auto kFunkChop = std::to_array<const char*>({"X...x.x.X...x...", "X..xX.x..x.xX.x.", "X.xxX.x.xxX.x.xx"});
constexpr auto kFunkBass = std::to_array<const char*>({"R.....R...R.....", "R..R..7...R..F..", "R..R.R7.F.R..3.5"});
constexpr auto kSoulComp = std::to_array<const char*>({"..C...C.", "..C.c.C.", "..C..cC."});
constexpr auto kSoulBass = std::to_array<const char*>({"R...R.F.", "R..R5...", "R.5.6.5."});
constexpr auto kSkank = std::to_array<const char*>({"..C...C.", "..C.c.C.", ".cC.ccC."});
constexpr auto kReggaeBass = std::to_array<const char*>({"R...R.5.", "..R.5.R.", "R.R.5.6."});
constexpr auto kDiscoChop = std::to_array<const char*>({"x.X.x.X.x.X.x.X.", "x.Xxx.Xxx.Xxx.Xx"});
constexpr auto kDiscoBass = std::to_array<const char*>({"R.O.R.O.R.O.R.O.", "R.O.R.O.R.O.5.6."});

constexpr auto kSamba = std::to_array<const char*>({"C..c..c.|.c..c..c", "C..c..c.|.c.c..c.", "C.cc.c.c|.c.c.c.c"});
constexpr auto kSambaBass = std::to_array<const char*>({"R..RF..F", "R..R5..5"});
constexpr auto kBolero = std::to_array<const char*>({"C.......", "C..c....", "C..c.c.."});
constexpr auto kBoleroBass = std::to_array<const char*>({"R..F..F.", "R..F..R."});
constexpr auto kMontuno = std::to_array<const char*>({"C.c..c.c|.c.c..c.", "C.c..c.c|.c..c.c."});
constexpr auto kTumbao = std::to_array<const char*>({"...F..R.", "...F..L."});
constexpr auto kTangoGuitar = std::to_array<const char*>({"C.C.C.C.", "C.C.C.c."});
constexpr auto kTangoBass = std::to_array<const char*>({"R...L...", "R..RL..."});

// ---- Piano --------------------------------------------------------------------------------------

constexpr auto kPianoSwing = std::to_array<const char*>({"...C....|..c.....", "C..c....", ".c..C...|...c..c.", "C..c..C.|.c..c..."});
constexpr auto kPianoBallad = std::to_array<const char*>({"C.......", "C...c...", "C..c..c."});
constexpr auto kPianoWaltz = std::to_array<const char*>({"C.....", "..C...|....c.", "C...c."});
constexpr auto kPianoBossa = std::to_array<const char*>({"C..c..c.|..c..c..", "C..c....|..c..c.."});
constexpr auto kPianoBlues = std::to_array<const char*>({"C.c.C.c.", "..C...C.", "C..cC..c"});
constexpr auto kPianoBackbeat = std::to_array<const char*>({"C...C...", "C.c.C.c.", "C..cC.c."});
constexpr auto kPianoShort = std::to_array<const char*>({"C...............", "C.....c...c.....", "C..c..c...c..c.."});
constexpr auto kPianoHold = std::to_array<const char*>({"C.......", "C...C...", "C.....c."});
constexpr auto kPianoSkank = std::to_array<const char*>({"..C...C.", "..C.c.C."});

// ---- Drums: {time, foot, snare, kick, perc} ------------------------------------------------------

constexpr auto kDrumSwing = std::to_array<DrumBar>({
    {"x.xxx.xx", "..x...x.", "........", "o...o...", nullptr},
    {"x.xxx.xx", "..x...x.", "...o....", "o...o...", nullptr},
    {"x.xxx.xx", "..x...x.", ".....o.o", "o...o..o", nullptr},
    {"x.xxx.xx", "..x...x.", "...o.x.o", "o..xo...", nullptr},
});
constexpr auto kDrumFour = std::to_array<DrumBar>({
    {"x.x.x.x.", "..x...x.", "........", "x.x.x.x.", nullptr},
    {"x.xxx.xx", "..x...x.", "........", "x.x.x.x.", nullptr},
    {"x.xxx.xx", "..x...x.", "...o...o", "x.x.x.x.", nullptr},
});
constexpr auto kDrumBrushSwing = std::to_array<DrumBar>({
    {"o.oxo.ox", "..x...x.", "........", "o...o...", nullptr},
    {"o.xxo.xx", "..x...x.", "........", "o...o..o", nullptr},
});
constexpr auto kDrumBallad = std::to_array<DrumBar>({
    {"W.......", "..x...x.", "........", "o.......", nullptr},
    {"W.......", "..x...x.", "......o.", "o...o...", nullptr},
});
constexpr auto kDrumWaltz = std::to_array<DrumBar>({
    {"x.xxx.", "..x.x.", "......", "o.....", nullptr},
    {"x.xxx.", "..x.x.", "...o..", "o.....", nullptr},
    {"x.xxxx", "..x.x.", ".o..o.", "o..o..", nullptr},
});
constexpr auto kDrumBossa = std::to_array<DrumBar>({
    {"xoxoxoxo", "..x...x.", "s..s..s.", "x..xx..x", nullptr}, {"xoxoxoxo", "..x...x.", "..s..s..", "x..xx..x", nullptr},
    {"xoxoxoxo", "..x...x.", "s..s..s.", "x..xx..x", nullptr}, {"xxxxxxxx", "..x...x.", "..s..s..", "x..xx..x", nullptr},
});
constexpr auto kDrumHot = std::to_array<DrumBar>({
    {"o.oxo.ox", "..x...x.", "........", "o.o.o.o.", nullptr},
    {"o.xxo.xx", "..x...x.", "........", "o.o.o.o.", nullptr},
});
constexpr auto kDrumModal = std::to_array<DrumBar>({
    {"x.xxx.xx", "..x...x.", "......o.", "o.......", nullptr},
    {"x.xxx.xx", "..x...x.", "..o..o..", "o..o....", nullptr},
    {"x.xxxxxx", "..x...x.", ".o.o..o.", "o..o..o.", nullptr},
});

constexpr auto kDrumSlowBlues = std::to_array<DrumBar>({
    {"xxxxxxxxxxxx", "............", "...X.....X..", "x.....x.....", nullptr},
    {"xxxxxxxxxxxx", "............", "...X.....X..", "x.....x..x..", nullptr},
    {"xxxxxxxxxxxx", "............", "...X.....X.o", "x..x..x..x..", nullptr},
});
constexpr auto kDrumShuffle = std::to_array<DrumBar>({
    {"xxxxxxxx", "........", "..X...X.", "x...x...", nullptr},
    {"xxxxxxxx", "........", "..X...X.", "x..xx...", nullptr},
    {"xxxxxxxx", "........", "..X.o.X.", "x..xx..x", nullptr},
});
constexpr auto kDrumRockEight = std::to_array<DrumBar>({
    {"xxxxxxxx", "........", "..X...X.", "x...x...", nullptr},
    {"xxxxxxxx", "........", "..X...X.", "x...x.x.", nullptr},
    {"xxxxxxOx", "........", "..X...X.", "x.x.x.x.", nullptr},
});
constexpr auto kDrumPop = std::to_array<DrumBar>({
    {"x.x.x.x.", "........", "..X...X.", "x.....x.", nullptr},
    {"xxxxxxxx", "........", "..X...X.", "x...x.x.", nullptr},
});
constexpr auto kDrumBalladPop = std::to_array<DrumBar>({
    {"x.x.x.x.", "........", "..s...s.", "x.......", nullptr},
    {"x.x.x.x.", "........", "..X...X.", "x.....x.", nullptr},
});
constexpr auto kDrumTrain = std::to_array<DrumBar>({
    {"x.x.x.x.", "........", "ooXoooXo", "x...x...", nullptr},
    {"x.x.x.x.", "........", "ooXoooXo", "x.x.x.x.", nullptr},
});
constexpr auto kDrumFolk = std::to_array<DrumBar>({
    {"x.x.x.x.", "........", "..s...s.", "x...x...", nullptr},
    {"xxxxxxxx", "........", "..s...s.", "x...x...", nullptr},
});
constexpr auto kDrumFunk = std::to_array<DrumBar>({
    {"xxxxxxxxxxxxxxxx", "................", "....X.......X...", "x.....x...x.....", nullptr},
    {"xxxxxxxxxxxxxxxx", "................", "....X..o.o..X...", "x..x..x...x.....", nullptr},
    {"xxxxxxOxxxxxxxOx", "................", "....X..o.o..X..o", "x..x..x...x..x..", nullptr},
});
constexpr auto kDrumSoul = std::to_array<DrumBar>({
    {"x.x.x.x.", "........", "..X...X.", "x..x....", "..t...t."},
    {"xxxxxxxx", "........", "..X...X.", "x..xx...", "..t...t."},
});
constexpr auto kDrumDisco = std::to_array<DrumBar>({
    {"x.O.x.O.x.O.x.O.", "................", "....X.......X...", "x...x...x...x...", nullptr},
    {"xxOxxxOxxxOxxxOx", "................", "....X.......X..o", "x...x...x...x...", nullptr},
});
constexpr auto kDrumOneDrop = std::to_array<DrumBar>({
    {"x.x.x.x.", "........", "....r...", "....X...", nullptr},
    {"x.x.x.xx", "........", "....r...", "....X...", nullptr},
    {"x.xxx.xx", "........", "....r..o", "....X...", nullptr},
});

constexpr auto kDrumSamba = std::to_array<DrumBar>({
    {"xxxxxxxx", "..x...x.", "x..x..x.", "o..xx..x", nullptr}, {"xxxxxxxx", "..x...x.", ".x..x..x", "o..xx..x", nullptr},
    {"xxxxxxxx", "..x...x.", "x..x..x.", "o..xx..x", "s.s.s.s."}, {"xxxxxxxx", "..x...x.", ".x..x.x.", "o..xx..x", "s.s.s.s."},
});
constexpr auto kDrumBolero = std::to_array<DrumBar>({
    {"x.x.x.x.", "........", "..x...xx", "x.......", "....g.j."},
    {"x.x.x.x.", "........", "..x..xxx", "x...x...", "....g.jj"},
});
constexpr auto kDrumMambo = std::to_array<DrumBar>({
    {"x.x.x.xx", "........", "........", "...x..x.", "m...h.hl"}, {"x.xx.x.x", "........", "..c..c..", "...x..x.", "m...h.hl"},
    {"x.x.x.xx", "........", "s..s..s.", "...x..x.", "m...h.hl"}, {"x.xx.x.x", "........", "..c..c..", "...x..x.", "m...h.hl"},
});
constexpr auto kDrumChaCha = std::to_array<DrumBar>({
    {"x.x.x.x.", "........", "........", "x...x...", "m...h.hl"},
    {"x.x.x.xx", "........", "......xx", "x...x...", "m...h.hl"},
});
constexpr auto kDrumAfro = std::to_array<DrumBar>({
    {"x.x.xx.x.x.x", "............", "............", "x.....x.....", "..l..h..m..h"},
    {"x.x.xx.x.x.x", "...x.....x..", "..........o.", "x.....x..x..", "..l..h..m..h"},
});

using Comp = std::span<const char* const>;

constexpr BandStyle style(const char* name, const char* family, const char* description, float tempo, int32_t beats,
                          int32_t steps, float swing, GripFamily grips, float strum, float gate, Comp comp, BassLine bass,
                          Comp bassPatterns, const char* guitar, const char* bassSound, const char* progression,
                          std::span<const DrumBar> drums, int32_t timeNote, const char* kit, Comp keys, const char* piano,
                          bool pairs = false) {
    return {name, family, description, tempo, beats, steps, swing, grips, strum, gate, comp, bass, bassPatterns, guitar,
            bassSound, progression, drums, timeNote, kit, keys, piano, pairs};
}

constexpr const char* kJazzPiano = "Jazz Club";
constexpr const char* kPlainPiano = "Studio Upright";
constexpr const char* kTines = "Tine Stage";
constexpr const char* kUpright = "Upright Walking";
constexpr const char* kFinger = "Fingered Electric";
constexpr const char* kFlat = "Flatwound Electric";

constexpr auto kStyles = std::to_array<BandStyle>({
    // ---- Jazz ------------------------------------------------------------------------------------
    style("Swing Comp", "Jazz", "Short chords around a walking bass and a ride, leaving room for you.", 132, 4, 2, 0.64f, GripFamily::Jazz, 6, 0.55f, kSwingComp, BassLine::Walking, {}, "Archtop Comp", kUpright, "Jazz Blues", kDrumSwing, kRide, "Bebop Sticks", kPianoSwing, kJazzPiano),
    style("Up-Tempo Bop", "Jazz", "Fast and light: the ride drives and everyone else stays out of the way.", 220, 4, 2, 0.58f, GripFamily::Jazz, 4, 0.4f, kSwingComp, BassLine::Walking, {}, "Archtop Comp", "Bebop Upright", "Rhythm Changes", kDrumSwing, kRide, "Bebop Sticks", kPianoSwing, kJazzPiano),
    style("Four to the Bar", "Jazz", "A chop on every beat, like a big band's rhythm guitar.", 168, 4, 2, 0.62f, GripFamily::Shell, 4, 0.4f, kFourToBar, BassLine::Walking, {}, "Archtop Comp", kUpright, "Rhythm Changes", kDrumFour, kRide, "Bebop Sticks", {}, kJazzPiano),
    style("Brush Swing", "Jazz", "Medium swing on brushes, quiet enough to talk over.", 118, 4, 2, 0.63f, GripFamily::Jazz, 6, 0.55f, kSwingComp, BassLine::Walking, {}, "Warm Archtop", kUpright, "ii-V-I", kDrumBrushSwing, kBrush, "Brush Kit", kPianoSwing, kJazzPiano),
    style("Jazz Ballad", "Jazz", "Slow and open: long chords, brushes going round, a bass in two.", 66, 4, 2, 0.58f, GripFamily::Jazz, 14, 0, kBallad, BassLine::Pattern, kBalladBass, "Warm Archtop", "Ballad Upright", "ii-V-I", kDrumBallad, kBrush, "Club Brushes", kPianoBallad, kJazzPiano),
    style("Jazz Waltz", "Jazz", "Three to the bar, with a line walking under it.", 150, 3, 2, 0.62f, GripFamily::Jazz, 6, 0.55f, kWaltz, BassLine::Walking, {}, "Archtop Comp", kUpright, "Cycle of Fifths", kDrumWaltz, kRide, "Bebop Sticks", kPianoWaltz, kJazzPiano),
    style("Modal Vamp", "Jazz", "Wide open and rarely changing: a floor to stretch out on.", 138, 4, 2, 0.62f, GripFamily::Jazz, 5, 0.9f, kModal, BassLine::Walking, {}, "Warm Archtop", "Bebop Upright", "Dorian Vamp", kDrumModal, kRide, "Bebop Sticks", kPianoSwing, kJazzPiano),
    style("Bossa Nova", "Jazz", "Soft syncopated chords over a steady two-note bass.", 130, 4, 2, 0.5f, GripFamily::Jazz, 3, 0.8f, kBossa, BassLine::Pattern, kBossaBass, "Bossa Nylon", "Gut String Bass", "Bossa Turnaround", kDrumBossa, kHat, "Brush Kit", kPianoBossa, kJazzPiano, true),
    style("Hot Club", "Jazz", "Fast acoustic pulse: thumb on the beat, chop on the backbeat.", 190, 4, 2, 0.56f, GripFamily::Jazz, 4, 0, kPompe, BassLine::Pattern, kTwoBass, "Picked Nylon", "Bebop Upright", "Minor Blues", kDrumHot, kBrush, "Brush Kit", {}, kJazzPiano),

    // ---- Blues -----------------------------------------------------------------------------------
    style("Slow Blues", "Blues", "Twelve-eight triplets rolling over the changes.", 62, 4, 3, 0.5f, GripFamily::Barre, 8, 0, kSlowBlues, BassLine::Pattern, kSlowBass, "Blues Humbucker", kFlat, "12-Bar Blues", kDrumSlowBlues, kRide, "Vintage Kit", {}, kPlainPiano),
    style("Boogie Shuffle", "Blues", "The classic low riff: root and fifth rocking to the sixth.", 122, 4, 2, 0.66f, GripFamily::Barre, 2, 0.42f, kBoogie, BassLine::Pattern, kBoogieBass, "Blues Humbucker", kFinger, "12-Bar Blues", kDrumShuffle, kHat, "Vintage Kit", kPianoBlues, kPlainPiano),
    style("Backbeat Shuffle", "Blues", "Chops on two and four, with the bass walking the changes.", 126, 4, 2, 0.66f, GripFamily::Jazz, 3, 0, kBackbeat, BassLine::Walking, {}, "Clean Single Coil", kFlat, "Quick Change Blues", kDrumShuffle, kHat, "Vintage Kit", kPianoBlues, kPlainPiano),
    style("Delta Fingerpick", "Blues", "Thumb keeps time while the fingers answer.", 96, 4, 2, 0.62f, GripFamily::Open, 0, 0, kDelta, BassLine::None, {}, "Dreadnought", "Gut String Bass", "8-Bar Blues", {}, kHat, "Vintage Kit", {}, kPlainPiano),
    style("Twelve-Eight Soul Blues", "Blues", "Slow and heavy, with an organ-like hold on the piano.", 58, 4, 3, 0.5f, GripFamily::Jazz, 8, 0, kSlowBlues, BassLine::Pattern, kSlowBass, "Clean Single Coil", kFlat, "Jazz Blues", kDrumSlowBlues, kRide, "Vintage Kit", {}, kTines),

    // ---- Latin -----------------------------------------------------------------------------------
    style("Samba", "Latin", "Two feet of a fast two-beat, and a syncopated guitar.", 104, 4, 2, 0.5f, GripFamily::Jazz, 3, 0.6f, kSamba, BassLine::Pattern, kSambaBass, "Bossa Nylon", "Gut String Bass", "Bossa Turnaround", kDrumSamba, kHat, "Brush Kit", kPianoBossa, kJazzPiano, true),
    style("Bolero", "Latin", "Slow and romantic, with bongos answering.", 84, 4, 2, 0.5f, GripFamily::Open, 6, 0, kBolero, BassLine::Pattern, kBoleroBass, "Spanish Cedar", "Gut String Bass", "Spanish Minor", kDrumBolero, kHat, "Brush Kit", kPianoHold, kJazzPiano),
    style("Mambo", "Latin", "A piano montuno, cowbell and congas over a bass that dodges the beat.", 182, 4, 2, 0.5f, GripFamily::Jazz, 3, 0.4f, kSoulComp, BassLine::Pattern, kTumbao, "Archtop Comp", kUpright, "Minor Vamp", kDrumMambo, DrumKit::kCowbell, "Studio Kit", kMontuno, kJazzPiano, true),
    style("Cha-Cha", "Latin", "Medium and bright, with the steps on four and one.", 118, 4, 2, 0.5f, GripFamily::Jazz, 3, 0.4f, kSoulComp, BassLine::Pattern, kTumbao, "Clean Single Coil", kUpright, "Turnaround", kDrumChaCha, DrumKit::kCowbell, "Studio Kit", kMontuno, kJazzPiano),
    style("Afro 6/8", "Latin", "The bell pattern everything else hangs from.", 112, 4, 3, 0.5f, GripFamily::Jazz, 4, 0.8f, kSlowBlues, BassLine::Pattern, kSlowBass, "Warm Archtop", kUpright, "Dorian Vamp", kDrumAfro, DrumKit::kCowbell, "Studio Kit", {}, kJazzPiano),
    style("Tango", "Latin", "Four square beats, with a bite on each.", 116, 4, 2, 0.5f, GripFamily::Barre, 3, 0.4f, kTangoGuitar, BassLine::Pattern, kTangoBass, "Spanish Spruce", "Bebop Upright", "Spanish Minor", {}, kHat, "Brush Kit", kPianoBallad, kPlainPiano),

    // ---- Funk and soul ---------------------------------------------------------------------------
    style("Funk", "Funk & Soul", "Sixteenth-note chops and a bass that sits on the one.", 104, 4, 4, 0.5f, GripFamily::Jazz, 2, 0, kFunkChop, BassLine::Pattern, kFunkBass, "Funk Single Coil", kFinger, "One-Chord Funk", kDrumFunk, kHat, "Funk Kit", kPianoShort, kTines),
    style("Soul", "Funk & Soul", "Warm backbeat, with tambourine on two and four.", 96, 4, 2, 0.5f, GripFamily::Jazz, 4, 0, kSoulComp, BassLine::Pattern, kSoulBass, "Clean Single Coil", kFlat, "Soul Changes", kDrumSoul, kHat, "Vintage Kit", kPianoBackbeat, kTines),
    style("Disco", "Funk & Soul", "Four on the floor, off-beat hats and an octave bass.", 118, 4, 4, 0.5f, GripFamily::Jazz, 2, 0, kDiscoChop, BassLine::Pattern, kDiscoBass, "Funk Single Coil", kFinger, "Minor Vamp", kDrumDisco, kHat, "Funk Kit", kPianoShort, kTines),
    style("Gospel Shuffle", "Funk & Soul", "A rolling swing with big chords on the backbeat.", 112, 4, 2, 0.64f, GripFamily::Barre, 4, 0, kSoulComp, BassLine::Walking, {}, "Clean Single Coil", kFinger, "Gospel Changes", kDrumShuffle, kHat, "Vintage Kit", kPianoBackbeat, kPlainPiano),
    style("Reggae One Drop", "Funk & Soul", "Everything leans on the off-beat, and the kick lands on three.", 76, 4, 2, 0.54f, GripFamily::Barre, 2, 0.45f, kSkank, BassLine::Pattern, kReggaeBass, "Clean Single Coil", kFinger, "Minor Vamp", kDrumOneDrop, kHat, "Vintage Kit", kPianoSkank, kPlainPiano),

    // ---- Rock and pop ----------------------------------------------------------------------------
    style("Eighths Rock", "Rock & Pop", "Plain, driving eighth notes.", 128, 4, 2, 0.5f, GripFamily::Barre, 3, 0, kRockRhythm, BassLine::Pattern, kRockBass, "Crunch Humbucker", "Picked Electric", "Three-Chord Rock", kDrumRockEight, kHat, "Rock Kit", kPianoBackbeat, kPlainPiano),
    style("Riff Rock", "Rock & Pop", "A power-chord riff on the low strings.", 136, 4, 2, 0.5f, GripFamily::Barre, 2, 0.42f, kPowerRiff, BassLine::Pattern, kRockBass, "Crunch Humbucker", "Picked Electric", "12-Bar Blues", kDrumRockEight, kHat, "Rock Kit", {}, kPlainPiano),
    style("Pop Strum", "Rock & Pop", "Wide strums with a plain bass underneath.", 96, 4, 2, 0.5f, GripFamily::Open, 12, 0, kPopStrum, BassLine::Pattern, kPopBass, "Grand Auditorium", kFinger, "Four Chords", kDrumPop, kHat, "Studio Kit", kPianoHold, kPlainPiano),
    style("Pop Ballad", "Rock & Pop", "Soft and steady, with a side stick and long piano chords.", 72, 4, 2, 0.5f, GripFamily::Open, 14, 0, kPopStrum, BassLine::Pattern, kPopBass, "Grand Auditorium", kFinger, "Minor Ballad", kDrumBalladPop, kHat, "Studio Kit", kPianoHold, kPlainPiano),

    // ---- Country and folk ------------------------------------------------------------------------
    style("Country Train", "Country & Folk", "Boom-chick guitar and a snare like a train.", 150, 4, 2, 0.5f, GripFamily::Open, 7, 0, kBoomChick, BassLine::Pattern, kCountryBass, "Dreadnought", kFinger, "Folk Changes", kDrumTrain, kHat, "Studio Kit", {}, kPlainPiano),
    style("Bluegrass", "Country & Folk", "Fast boom-chick, with no drums to get in the way.", 180, 4, 2, 0.5f, GripFamily::Open, 6, 0, kBoomChick, BassLine::Pattern, kCountryBass, "Dreadnought", kUpright, "Folk Changes", {}, kHat, "Studio Kit", {}, kPlainPiano),
    style("Travis Picking", "Country & Folk", "The thumb swings between two bass strings under a rolling melody.", 104, 4, 2, 0.5f, GripFamily::Open, 0, 0, kTravis, BassLine::None, {}, "Fingerstyle Steel", "Gut String Bass", "Folk Changes", {}, kHat, "Brush Kit", {}, kPlainPiano),
    style("Arpeggio Ballad", "Country & Folk", "Each chord unrolled across the strings.", 72, 4, 2, 0.5f, GripFamily::Open, 0, 0, kArpBallad, BassLine::None, {}, "Fingerstyle Steel", "Ballad Upright", "Minor Ballad", {}, kHat, "Brush Kit", {}, kPlainPiano),
    style("Folk Strum", "Country & Folk", "An open-chord strum that gets busier as you ask.", 112, 4, 2, 0.5f, GripFamily::Open, 9, 0, kFolkStrum, BassLine::None, {}, "Dreadnought", "Gut String Bass", "Folk Changes", kDrumFolk, kHat, "Brush Kit", {}, kPlainPiano),
    style("Folk Waltz", "Country & Folk", "Three to the bar, with a bass on one.", 126, 3, 2, 0.5f, GripFamily::Open, 7, 0, kSpanishWaltz, BassLine::None, {}, "Dreadnought", "Gut String Bass", "Folk Changes", {}, kHat, "Brush Kit", {}, kPlainPiano),

    // ---- Spanish ---------------------------------------------------------------------------------
    style("Rumba Flamenca", "Spanish", "Fast nail strums with a muted slap on the off-beat.", 108, 4, 2, 0.5f, GripFamily::Open, 4, 0, kRumba, BassLine::Pattern, kRumbaBass, "Flamenco Nail", "Gut String Bass", "Andalusian Cadence", {}, kHat, "Brush Kit", {}, kPlainPiano),
    style("Spanish Arpeggio", "Spanish", "Triplets across the top strings, with the bass on the beat.", 66, 3, 3, 0.5f, GripFamily::Open, 0, 0, kSpanishArp, BassLine::None, {}, "Spanish Cedar", "Ballad Upright", "Spanish Minor", {}, kHat, "Brush Kit", {}, kPlainPiano),
    style("Spanish Waltz", "Spanish", "Bass on one, chords on two and three.", 132, 3, 2, 0.5f, GripFamily::Open, 7, 0, kSpanishWaltz, BassLine::None, {}, "Spanish Spruce", "Gut String Bass", "Spanish Minor", {}, kHat, "Brush Kit", {}, kPlainPiano),
});

// ---- Charts ---------------------------------------------------------------------------------------

constexpr auto kProgressions = std::to_array<BandProgression>({
    // Blues forms
    {"12-Bar Blues", "Blues Forms", "C7 | C7 | C7 | C7 | F7 | F7 | C7 | C7 | G7 | F7 | C7 | G7", "Boogie Shuffle"},
    {"Quick Change Blues", "Blues Forms", "C7 | F7 | C7 | C7 | F7 | F7 | C7 | C7 | G7 | F7 | C7 | G7", "Backbeat Shuffle"},
    {"Jazz Blues", "Blues Forms", "C7 | F7 | C7 | Gm7 C7 | F7 | Fdim7 | C7 | Em7 A7 | Dm7 | G7 | C7 A7 | Dm7 G7", "Swing Comp"},
    {"Bebop Blues", "Blues Forms", "Cmaj7 | Bm7b5 E7 | Am7 D7 | Gm7 C7 | F7 | Fm7 Bb7 | Em7 A7 | Ebm7 Ab7 | Dm7 | G7 | Em7 A7 | Dm7 G7", "Up-Tempo Bop"},
    {"Minor Blues", "Blues Forms", "Cm7 | Cm7 | Cm7 | Cm7 | Fm7 | Fm7 | Cm7 | Cm7 | Ab7 | G7 | Cm7 | G7", "Swing Comp"},
    {"Jazz Minor Blues", "Blues Forms", "Cm7 | Fm7 | Cm7 | Cm7 | Fm7 | Fm7 | Cm7 | Cm7 | Dm7b5 | G7b9 | Cm7 Ab7 | Dm7b5 G7b9", "Swing Comp"},
    {"8-Bar Blues", "Blues Forms", "C7 | G7 | F7 | F7 | C7 | G7 | C7 F7 | C7 G7", "Delta Fingerpick"},
    {"16-Bar Blues", "Blues Forms", "C7 | C7 | C7 | C7 | C7 | C7 | C7 | C7 | F7 | F7 | C7 | C7 | G7 | F7 | C7 | G7", "Boogie Shuffle"},
    {"Slow Blues Turnaround", "Blues Forms", "C7 | F7 | C7 | C7 | F7 | F#dim7 | C7 | A7 | Dm7 | G7 | C7 F7 | C7 G7", "Slow Blues"},

    // Jazz harmony practice: forms and patterns, not tunes
    {"ii-V-I", "Jazz Practice", "Dm7 | G7 | Cmaj7 | Cmaj7", "Brush Swing"},
    {"Short ii-V-I", "Jazz Practice", "Dm7 G7 | Cmaj7", "Swing Comp"},
    {"Minor ii-V-i", "Jazz Practice", "Dm7b5 | G7b9 | Cm7 | Cm7", "Swing Comp"},
    {"Major and Minor ii-V", "Jazz Practice", "Dm7 | G7 | Cmaj7 | Cmaj7 | Dm7b5 | G7b9 | Cm7 | Cm7", "Swing Comp"},
    {"ii-V Down in Tones", "Jazz Practice", "Dm7 G7 | Cmaj7 | Cm7 F7 | Bbmaj7 | Bbm7 Eb7 | Abmaj7 | Abm7 Db7 | Gbmaj7", "Swing Comp"},
    {"ii-V Down in Semitones", "Jazz Practice", "Dm7 G7 | Dbm7 Gb7 | Cm7 F7 | Bm7 E7 | Bbm7 Eb7 | Am7 D7 | Abm7 Db7 | Gm7 C7", "Up-Tempo Bop"},
    {"Cycle of Fifths", "Jazz Practice", "Am7 | D7 | Gmaj7 | Cmaj7 | F#m7b5 | B7 | Em7 | Em7", "Jazz Waltz"},
    {"Dominant Cycle", "Jazz Practice", "E7 | A7 | D7 | G7 | C7 | F7 | Bb7 | Eb7 | Ab7 | Db7 | Gb7 | B7", "Swing Comp"},
    {"All Twelve Major", "Jazz Practice", "Cmaj7 | Fmaj7 | Bbmaj7 | Ebmaj7 | Abmaj7 | Dbmaj7 | Gbmaj7 | Bmaj7 | Emaj7 | Amaj7 | Dmaj7 | Gmaj7", "Brush Swing"},
    {"All Twelve Minor", "Jazz Practice", "Cm7 | Fm7 | Bbm7 | Ebm7 | Abm7 | Dbm7 | Gbm7 | Bm7 | Em7 | Am7 | Dm7 | Gm7", "Brush Swing"},
    {"Turnaround", "Jazz Practice", "Cmaj7 Am7 | Dm7 G7", "Swing Comp"},
    {"Passing Turnaround", "Jazz Practice", "Cmaj7 C#dim7 | Dm7 D#dim7 | Em7 A7 | Dm7 G7", "Swing Comp"},
    {"Tritone Turnaround", "Jazz Practice", "Cmaj7 Eb7 | Dm7 Db7", "Swing Comp"},
    {"Three-Tonic Cycle", "Jazz Practice", "Cmaj7 Eb7 | Abmaj7 B7 | Emaj7 G7 | Cmaj7", "Up-Tempo Bop"},
    {"Rhythm Changes", "Jazz Practice",
     "C6 Am7 | Dm7 G7 | Em7 A7 | Dm7 G7 | C6 C7 | F6 Fdim7 | C6 G7 | C6 | "
     "C6 Am7 | Dm7 G7 | Em7 A7 | Dm7 G7 | C6 C7 | F6 Fdim7 | C6 G7 | C6 | "
     "E7 | E7 | A7 | A7 | D7 | D7 | G7 | G7 | "
     "C6 Am7 | Dm7 G7 | Em7 A7 | Dm7 G7 | C6 C7 | F6 Fdim7 | C6 G7 | C6", "Four to the Bar"},
    {"Rhythm Bridge", "Jazz Practice", "E7 | E7 | A7 | A7 | D7 | D7 | G7 | G7", "Four to the Bar"},
    {"AABA Major Form", "Jazz Practice",
     "Cmaj7 | A7 | Dm7 | G7 | Em7 | A7 | Dm7 G7 | Cmaj7 | Cmaj7 | A7 | Dm7 | G7 | Em7 | A7 | Dm7 G7 | Cmaj7 | "
     "Gm7 | C7 | Fmaj7 | Fmaj7 | Am7 | D7 | Dm7 | G7 | Cmaj7 | A7 | Dm7 | G7 | Em7 | A7 | Dm7 G7 | Cmaj7", "Swing Comp"},
    {"AABA Minor Form", "Jazz Practice",
     "Cm7 | Cm7 | Dm7b5 | G7b9 | Cm7 | Cm7 | Ab7 | G7 | Cm7 | Cm7 | Dm7b5 | G7b9 | Cm7 | Cm7 | Ab7 G7 | Cm7 | "
     "Fm7 | Bb7 | Ebmaj7 | Ebmaj7 | Abmaj7 | Dm7b5 G7 | Cm7 | G7b9 | Cm7 | Cm7 | Dm7b5 | G7b9 | Cm7 | Cm7 | Ab7 G7 | Cm7", "Swing Comp"},
    {"ABAC Form", "Jazz Practice",
     "Cmaj7 | Cmaj7 | Dm7 | G7 | Em7 | A7 | Dm7 | Dm7 | Fm7 | Bb7 | Cmaj7 | Am7 | D7 | D7 | Dm7 | G7 | "
     "Cmaj7 | Cmaj7 | Dm7 | G7 | Em7 | A7 | Dm7 | Dm7 | Fmaj7 | Fm7 | Em7 | A7 | Dm7 | G7 | Cmaj7 | G7", "Brush Swing"},
    {"Dorian Vamp", "Jazz Practice", "Dm9 | Dm9 | Dm9 | Dm9 | Dm9 | Dm9 | Dm9 | Dm9", "Modal Vamp"},
    {"Two-Mode Form", "Jazz Practice", "Dm9 | Dm9 | Dm9 | Dm9 | Dm9 | Dm9 | Dm9 | Dm9 | Ebm9 | Ebm9 | Ebm9 | Ebm9 | Dm9 | Dm9 | Dm9 | Dm9", "Modal Vamp"},
    {"Lydian Float", "Jazz Practice", "Cmaj9 | Cmaj9 | Ebmaj9 | Ebmaj9 | Abmaj9 | Abmaj9 | Dbmaj9 | Dbmaj9", "Modal Vamp"},
    {"Altered Dominant Drill", "Jazz Practice", "G7#9 | G7#9 | Cmaj7 | Cmaj7 | A7b9 | A7b9 | Dm7 | Dm7", "Swing Comp"},
    {"Slash Pedal", "Jazz Practice", "C/G | Db/G | Eb/G | Db/G", "Modal Vamp"},
    {"Ballad Changes", "Jazz Practice", "Cmaj7 Am7 | Dm7 G7 | Em7 A7 | Dm7 G7 | Cmaj7 C7 | Fmaj7 Fm7 | Em7 A7 | Dm7 G7", "Jazz Ballad"},
    {"Jazz Waltz Form", "Jazz Practice", "Dm7 | Dm7 | G7 | G7 | Cmaj7 | Cmaj7 | Fmaj7 | Fmaj7 | Bm7b5 | E7 | Am7 | Am7 | Dm7 | G7 | Cmaj7 | Cmaj7", "Jazz Waltz"},

    // Latin
    {"Bossa Turnaround", "Latin", "Am7 | D9 | Gmaj7 | E7b9", "Bossa Nova"},
    {"Bossa Form", "Latin", "Cmaj7 | Cmaj7 | Dm7 | G7 | Em7 | A7 | Dm7 | G7 | Cmaj7 | Cm7 F7 | Bbmaj7 | Bbm7 Eb7 | Dm7 | G7 | Cmaj7 | G7", "Bossa Nova"},
    {"Minor Samba", "Latin", "Am7 | Am7 | Dm7 | Dm7 | Bm7b5 | E7b9 | Am7 | E7b9", "Samba"},
    {"Minor Vamp", "Latin", "Am7 D7 | Am7 D7", "Mambo"},
    {"Two-Chord Montuno", "Latin", "Dm7 G7 | Cmaj7 Cmaj7", "Cha-Cha"},
    {"Three-Chord Montuno", "Latin", "C F | G F", "Mambo"},
    {"Bolero Form", "Latin", "Am | Am | Dm | Dm | E7 | E7 | Am | Am | Dm | G7 | Cmaj7 | Fmaj7 | Bm7b5 | E7 | Am | E7", "Bolero"},
    {"Tango Form", "Latin", "Am | Am | E7 | E7 | E7 | E7 | Am | Am | Dm | Am | E7 | Am", "Tango"},

    // Funk, soul and pop
    {"One-Chord Funk", "Funk & Soul", "C9 | C9 | C9 | C9", "Funk"},
    {"Two-Chord Funk", "Funk & Soul", "Em7 | A9 | Em7 | A9", "Funk"},
    {"Soul Changes", "Funk & Soul", "Cmaj7 | Am7 | Dm7 | G7", "Soul"},
    {"Gospel Changes", "Funk & Soul", "C C7 | F Fm | C G7 | C", "Gospel Shuffle"},
    {"Minor Groove", "Funk & Soul", "Am7 | Dm7 | Am7 | E7", "Soul"},
    {"Offbeat Two-Chord", "Funk & Soul", "Am | G | Am | G", "Reggae One Drop"},
    {"Three-Chord Rock", "Rock & Pop", "C | F | G | F", "Eighths Rock"},
    {"Four Chords", "Rock & Pop", "C | G | Am | F", "Pop Strum"},
    {"Doo-Wop Changes", "Rock & Pop", "C | Am | F | G", "Pop Ballad"},
    {"Minor Ballad", "Rock & Pop", "Am | F | C | G", "Pop Ballad"},
    {"Descending Bass", "Rock & Pop", "C C/B | Am Am/G | F C/E | Dm G", "Pop Ballad"},
    {"Canon", "Rock & Pop", "C G | Am Em | F C | F G", "Pop Strum"},
    {"Mixolydian Rock", "Rock & Pop", "C | Bb | F | C", "Eighths Rock"},
    {"Natural Minor Rock", "Rock & Pop", "Am | G | F | E7", "Riff Rock"},

    // Traditional and very old music, free everywhere
    {"When the Saints", "Traditional", "C | C | C | C | C | C | G7 | G7 | C | C7 | F | Fm | C G7 | C", "Gospel Shuffle"},
    {"Amazing Grace", "Traditional", "C | C | F | C | C | C | G7 | G7 | C | C | F | C | C G7 | C", "Folk Waltz"},
    {"Swing Low", "Traditional", "C | F C | C | G7 | C | F C | C G7 | C", "Gospel Shuffle"},
    {"Down by the Riverside", "Traditional", "C | C | C | G7 | G7 | C | C | C | F | C | C | G7 | C | C7 | G7 | C", "Gospel Shuffle"},
    {"Nobody Knows the Trouble", "Traditional", "C F | C | C | Am G7 | C F | C | C G7 | C", "Jazz Ballad"},
    {"Careless Love", "Traditional", "C | G7 | C | C | C | C7 | F | Fm | C | G7 | C | C", "Delta Fingerpick"},
    {"Frankie and Johnny", "Traditional", "C | C | C | C | F | F | C | C | G7 | F | C | C", "Delta Fingerpick"},
    {"House of the Rising Sun", "Traditional", "Am C | D F | Am C | E7 E7 | Am C | D F | Am E7 | Am E7", "Folk Waltz"},
    {"Greensleeves", "Traditional", "Am | G | Am | E | Am | G | Am E | Am | C | G | Am | E | C | G | Am E | Am", "Spanish Waltz"},
    {"Scarborough Fair", "Traditional", "Am | Am | G | Am | C | Am | Am | D | Am | C | G | F | Am | G | Am | Am", "Folk Waltz"},
    {"Shenandoah", "Traditional", "C | F C | C | Am | F | C | G7 | C | C | F | C | Am | F C | G7 C | C | C", "Arpeggio Ballad"},
    {"Londonderry Air", "Traditional", "C | C7 | F | C | C | Am | D7 | G7 | C | C7 | F | Fm | C | G7 | C | C", "Arpeggio Ballad"},
    {"Auld Lang Syne", "Traditional", "C | G7 | C | F | C | G7 | F C | G7 C", "Folk Strum"},
    {"La Cucaracha", "Traditional", "C | C | G7 | G7 | G7 | G7 | C | C", "Cha-Cha"},
    {"Spanish Romance", "Traditional", "Am | Am | Am | Am | Am | Dm | G7 | C | C | C | F | Dm | E7 | E7 | Am | Am", "Spanish Arpeggio"},
    {"Maple Leaf Rag Strain", "Traditional", "Ab | Ab | Eb7 | Ab | C7 | Fm | Ab Eb7 | Ab", "Four to the Bar"},
    {"Andalusian Cadence", "Traditional", "Am | G | F | E", "Rumba Flamenca"},
    {"Spanish Minor", "Traditional", "Am | Dm | E7 | Am", "Spanish Waltz"},
    {"Folk Changes", "Traditional", "C | F | G | C", "Folk Strum"},
});

}  // namespace

std::span<const BandStyle> bandStyles() noexcept { return kStyles; }
std::span<const BandProgression> bandProgressions() noexcept { return kProgressions; }

}  // namespace hk

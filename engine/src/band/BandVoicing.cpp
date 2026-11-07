/**
 * @file BandVoicing.cpp
 * @brief Grip tables and the choice between them.
 */
#include "band/BandVoicing.h"

#include <algorithm>
#include <cstdlib>

namespace hk {
namespace {

constexpr int32_t kX = -9;  ///< A string not played. Frets of a movable shape may be just below its root.
constexpr std::array<int32_t, 6> kOpen = {40, 45, 50, 55, 59, 64};
constexpr int32_t kKinds = static_cast<int32_t>(ChordKind::Count);

using Frets = std::array<int8_t, 6>;

/** A movable shape: frets relative to the root's, with the root on the E and on the A string. */
struct Movable {
    Frets onE, onA;
};

/** Full shapes, in the order of ChordKind. */
constexpr std::array<Movable, kKinds> kBarre = {{
    {{0, 2, 2, 1, 0, 0}, {kX, 0, 2, 2, 2, 0}},        // major
    {{0, 2, 2, 0, 0, 0}, {kX, 0, 2, 2, 1, 0}},        // minor
    {{0, 2, 0, 1, 0, 0}, {kX, 0, 2, 0, 2, 0}},        // 7
    {{0, kX, 1, 1, 0, kX}, {kX, 0, 2, 1, 2, 0}},      // maj7
    {{0, 2, 0, 0, 0, 0}, {kX, 0, 2, 0, 1, 0}},        // m7
    {{0, kX, -1, 1, 0, kX}, {kX, 0, 2, 2, 2, 2}},     // 6
    {{0, kX, -1, 0, 0, kX}, {kX, 0, 2, 2, 1, 2}},     // m6
    {{0, kX, 0, 0, -1, kX}, {kX, 0, 1, 0, 1, kX}},    // m7b5
    {{0, kX, -1, 0, -1, kX}, {kX, 0, 1, -1, 1, kX}},  // dim7
    {{0, 2, 2, 2, 0, 0}, {kX, 0, 2, 2, 3, 0}},        // sus4
    {{0, 2, 0, 2, 0, 0}, {kX, 0, 2, 0, 3, 0}},        // 7sus4
    {{0, kX, 2, 1, 1, kX}, {kX, 0, 3, 2, 2, kX}},     // aug
    {{0, kX, 1, 0, 0, kX}, {kX, 0, 2, 1, 1, kX}},     // mM7
    {{0, kX, 0, 1, 0, 2}, {kX, 0, -1, 0, 0, 0}},      // 9
    {{0, kX, 0, 1, 2, kX}, {kX, 0, -1, 0, 0, 2}},     // 13
    {{0, kX, 0, 1, 0, 1}, {kX, 0, -1, 0, -1, kX}},    // 7b9
    {{0, kX, 0, 1, kX, 3}, {kX, 0, -1, 0, 1, kX}},    // 7#9
    {{0, kX, 1, 1, 0, 2}, {kX, 0, -1, 1, 0, kX}},     // maj9
    {{0, kX, 0, 0, 0, 2}, {kX, 0, -2, 0, 0, kX}},     // m9
}};

/** Close four-note grips for jazz, where the bass has the bottom. Plain chords gain a colour. */
constexpr std::array<Movable, kKinds> kJazz = {{
    {{0, kX, -1, 1, 0, kX}, {kX, 0, -1, 1, 0, kX}},   // major, as a 6 or a maj9
    {{0, kX, 0, 0, 0, kX}, {kX, 0, -2, 0, 0, kX}},    // minor, as a m7 or a m9
    {{0, kX, 0, 1, 0, kX}, {kX, 0, -1, 0, 0, kX}},    // 7, and a 9 on the A string
    {{0, kX, 1, 1, 0, kX}, {kX, 0, -1, 1, 0, kX}},    // maj7
    {{0, kX, 0, 0, 0, kX}, {kX, 0, -2, 0, 0, kX}},    // m7
    {{0, kX, -1, 1, 0, kX}, {kX, 0, -1, 1, 0, kX}},   // 6
    {{0, kX, -1, 0, 0, kX}, {kX, 0, -2, -1, 0, kX}},  // m6
    {{0, kX, 0, 0, -1, kX}, {kX, 0, 1, 0, 1, kX}},    // m7b5
    {{0, kX, -1, 0, -1, kX}, {kX, 0, 1, -1, 1, kX}},  // dim7
    {{0, kX, 0, 2, 0, kX}, {kX, 0, 0, 0, 0, kX}},     // sus4
    {{0, kX, 0, 2, 0, kX}, {kX, 0, 0, 0, 0, kX}},     // 7sus4
    {{0, kX, 2, 1, 1, kX}, {kX, 0, 3, 2, 2, kX}},     // aug
    {{0, kX, 1, 0, 0, kX}, {kX, 0, 2, 1, 1, kX}},     // mM7
    {{0, kX, 0, 1, 0, 2}, {kX, 0, -1, 0, 0, kX}},     // 9
    {{0, kX, 0, 1, 2, kX}, {kX, 0, -1, 0, 0, 2}},     // 13
    {{0, kX, 0, 1, 0, 1}, {kX, 0, -1, 0, -1, kX}},    // 7b9
    {{0, kX, 0, 1, kX, 3}, {kX, 0, -1, 0, 1, kX}},    // 7#9
    {{0, kX, 1, 1, 0, 2}, {kX, 0, -1, 1, 0, kX}},     // maj9
    {{0, kX, 0, 0, 0, 2}, {kX, 0, -2, 0, 0, kX}},     // m9
}};

/** A first-position shape, in absolute frets. */
struct OpenShape {
    int32_t root;
    ChordKind kind;
    Frets frets;
};

constexpr int8_t kM = kX;
constexpr std::array<OpenShape, 30> kOpenShapes = {{
    {0, ChordKind::Major, {kM, 3, 2, 0, 1, 0}},     {2, ChordKind::Major, {kM, kM, 0, 2, 3, 2}},
    {4, ChordKind::Major, {0, 2, 2, 1, 0, 0}},      {5, ChordKind::Major, {kM, kM, 3, 2, 1, 1}},
    {7, ChordKind::Major, {3, 2, 0, 0, 0, 3}},      {9, ChordKind::Major, {kM, 0, 2, 2, 2, 0}},
    {2, ChordKind::Minor, {kM, kM, 0, 2, 3, 1}},    {4, ChordKind::Minor, {0, 2, 2, 0, 0, 0}},
    {9, ChordKind::Minor, {kM, 0, 2, 2, 1, 0}},     {0, ChordKind::Dom7, {kM, 3, 2, 3, 1, 0}},
    {2, ChordKind::Dom7, {kM, kM, 0, 2, 1, 2}},     {4, ChordKind::Dom7, {0, 2, 0, 1, 0, 0}},
    {7, ChordKind::Dom7, {3, 2, 0, 0, 0, 1}},       {9, ChordKind::Dom7, {kM, 0, 2, 0, 2, 0}},
    {11, ChordKind::Dom7, {kM, 2, 1, 2, 0, 2}},     {2, ChordKind::Min7, {kM, kM, 0, 2, 1, 1}},
    {4, ChordKind::Min7, {0, 2, 0, 0, 0, 0}},       {9, ChordKind::Min7, {kM, 0, 2, 0, 1, 0}},
    {0, ChordKind::Maj7, {kM, 3, 2, 0, 0, 0}},      {2, ChordKind::Maj7, {kM, kM, 0, 2, 2, 2}},
    {5, ChordKind::Maj7, {kM, kM, 3, 2, 1, 0}},     {7, ChordKind::Maj7, {3, 2, 0, 0, 0, 2}},
    {9, ChordKind::Maj7, {kM, 0, 2, 1, 2, 0}},      {4, ChordKind::Sus4, {0, 2, 2, 2, 0, 0}},
    {9, ChordKind::Sus4, {kM, 0, 2, 2, 3, 0}},      {2, ChordKind::Sus4, {kM, kM, 0, 2, 3, 3}},
    {0, ChordKind::Maj6, {kM, 3, 2, 2, 1, 0}},      {7, ChordKind::Maj6, {3, 2, 0, 0, 0, 0}},
    {9, ChordKind::Dom7Sus4, {kM, 0, 2, 0, 3, 0}},  {4, ChordKind::Dom7Sus4, {0, 2, 0, 2, 0, 0}},
}};

/** Fills in a voicing from frets on each string, finding the root and the note a thumb takes. */
GuitarVoicing fromFrets(const Frets& frets, int32_t offset, int32_t rootClass) noexcept {
    GuitarVoicing v;
    int32_t lowest = -1;
    bool rooted = false;
    for (int32_t s = 0; s < GuitarVoicing::kStrings; ++s) {
        const auto i = static_cast<size_t>(s);
        if (frets[i] == kX) continue;
        v.notes[i] = kOpen[i] + offset + frets[i];
        if (lowest < 0) lowest = s;
        if (!rooted && v.notes[i] % 12 == rootClass) {
            v.bassString = s;
            rooted = true;
        }
    }
    if (!rooted) v.bassString = lowest >= 0 ? lowest : 0;
    const auto root = static_cast<size_t>(v.bassString);
    const int32_t rootNote = v.notes[root];
    // A fifth below on the next string down, the way a thumb swings between them. From the bottom
    // string there is nothing below, so it goes a fifth up instead.
    v.altBass = v.bassString > 0 && rootNote - 7 >= kOpen[0] ? rootNote - 7 : rootNote + 7;
    v.fret = offset;
    return v;
}

int32_t cost(int32_t rootFret, int32_t handFret) noexcept { return std::abs(rootFret - handFret); }

}  // namespace

int32_t GuitarVoicing::soundingString(int32_t string) const noexcept {
    for (int32_t s = string; s < kStrings; ++s) {
        if (notes[static_cast<size_t>(s)] >= 0) return s;
    }
    for (int32_t s = kStrings - 1; s >= 0; --s) {
        if (notes[static_cast<size_t>(s)] >= 0) return s;
    }
    return 0;
}

int32_t GuitarVoicing::count() const noexcept {
    int32_t total = 0;
    for (const int32_t note : notes) total += note >= 0 ? 1 : 0;
    return total;
}

GuitarVoicing voiceChord(const BandChord& chord, GripFamily family, int32_t handFret) noexcept {
    if (family == GripFamily::Open) {
        for (const OpenShape& shape : kOpenShapes) {
            if (shape.root == chord.root && shape.kind == chord.kind) {
                GuitarVoicing v = fromFrets(shape.frets, 0, chord.root);
                v.fret = 2;
                return v;
            }
        }
    }

    const auto& table = family == GripFamily::Jazz || family == GripFamily::Shell ? kJazz : kBarre;
    const Movable& shape = table[static_cast<size_t>(chord.kind)];
    // The root's lowest fret for each string, then the octave nearest the hand. Some shapes reach
    // below the root's fret, so they can only go as low as the fret they reach still exists.
    const auto rootFret = [&](const Frets& frets, int32_t openClass) {
        int32_t reach = 0;
        for (const int8_t fret : frets) {
            if (fret != kX) reach = std::min<int32_t>(reach, fret);
        }
        int32_t fret = (chord.root - openClass + 12) % 12;
        if (fret < std::max(1, -reach)) fret += 12;
        return fret;
    };
    const int32_t fretE = rootFret(shape.onE, 4);
    const int32_t fretA = rootFret(shape.onA, 9);
    const bool useE = cost(fretE, handFret) <= cost(fretA, handFret);
    GuitarVoicing v = fromFrets(useE ? shape.onE : shape.onA, useE ? fretE : fretA, chord.root);

    if (family == GripFamily::Shell) {
        // Only the three lowest strings: a rhythm player's chop, with no top to get in the way.
        int32_t kept = 0;
        for (int32_t& note : v.notes) {
            if (note < 0) continue;
            if (++kept > 3) note = -1;
        }
    }
    return v;
}

}  // namespace hk

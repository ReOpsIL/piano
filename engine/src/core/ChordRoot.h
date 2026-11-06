/**
 * @file ChordRoot.h
 * @brief Finds the root of a chord from its pitch classes, fast enough for the audio thread.
 *
 * Chord naming proper lives in the app (`ChordTheory`), which has time and needs a full name. A
 * left hand driving a bass line needs one answer in the same block as the key press, so this is a
 * bounded search over a short list of chord shapes. Ties go to the lowest note played, because an
 * Am7 and a C6 are the same notes and only the bass tells them apart.
 */
#pragma once

#include <array>
#include <bit>
#include <cstdint>

namespace hk {

/**
 * Root pitch class (0..11) of the notes in `pitchClasses` (bit n set for pitch class n), or -1 if
 * empty. `bassClass` is the pitch class of the lowest note.
 */
inline int32_t chordRoot(uint32_t pitchClasses, int32_t bassClass) noexcept {
    if (pitchClasses == 0) return -1;
    // Intervals above the root as bit masks, most specific first.
    static constexpr std::array<uint32_t, 10> kShapes = {
        0b0010'1001'0001,  // major 7
        0b0100'1001'0001,  // dominant 7
        0b0100'1000'1001,  // minor 7
        0b0100'0100'1001,  // half-diminished 7
        0b0000'1001'0001,  // major
        0b0000'1000'1001,  // minor
        0b0000'0100'1001,  // diminished
        0b0001'0001'0001,  // augmented
        0b0000'1010'0001,  // sus4
        0b0000'1000'0101,  // sus2
    };
    int32_t best = bassClass;
    int32_t bestScore = -1;
    for (int32_t offset = 0; offset < 12; ++offset) {
        // Try the bass first, so a tie keeps it.
        const int32_t root = (bassClass + offset) % 12;
        if (((pitchClasses >> root) & 1u) == 0) continue;
        const uint32_t relative = ((pitchClasses >> root) | (pitchClasses << (12 - root))) & 0xFFFu;
        for (const uint32_t shape : kShapes) {
            const int32_t covered = std::popcount(relative & shape);
            const int32_t missing = std::popcount(shape & ~relative);
            const int32_t extra = std::popcount(relative & ~shape);
            const int32_t score = 4 * covered - 3 * missing - 2 * extra;
            if (score > bestScore) {
                bestScore = score;
                best = root;
            }
        }
    }
    return best;
}

}  // namespace hk

/**
 * @file Ambience.h
 * @brief The surroundings of a patch: up to two scenes, placed around the music.
 *
 * Two scenes can run together (rain on a window with a fire in the room). The shared stage then
 * sets how they sit around the instruments:
 *  - Distance moves them away: distant sound loses its highs and level to the air.
 *  - Width sets how far they spread.
 *  - Evolve lets the level wander slowly, so a long scene never sounds like a loop.
 *  - Duck lowers them while you play, as an engineer would ride a fader, and brings them back in
 *    the pauses, so a loud scene never fights the music.
 *  - Follow is the opposite: the scene grows while you play and fades when you stop.
 *  - Low Cut takes away the rumble that would sit on the left hand.
 *  - Drift moves the scene slowly from side to side.
 *  - Swell makes it rise and fall like breathing, over Swell Time.
 *
 * Ambience is mixed before the room, so it shares the patch's space. It belongs to the whole patch
 * like Room and Output, plays with no keys held, and is skipped completely while off.
 */
#pragma once

#include <array>
#include <cstdint>

#include "dsp/Filters.h"
#include "dsp/Random.h"
#include "dsp/Simd.h"
#include "fx/AmbienceScene.h"

namespace hk {

struct AmbienceSettings {
    int32_t scene = 0, scene2 = 0;  ///< 0 off; see AmbienceScene.h.
    float level = 0.5f;
    float blend = 0.5f;     ///< 0 first scene only, 0.5 both at full level, 1 second only.
    float tone = 0.0f;      ///< -1 dark .. +1 bright.
    float motion = 0.5f;    ///< 0..1.
    float distance = 0.0f;  ///< 0 close .. 1 far away.
    float width = 1.0f;     ///< 0 mono, 1 as generated, 1.5 extra wide.
    float duck = 0.0f;      ///< 0 none .. 1 falls about 18 dB while playing.
    float evolve = 0.25f;   ///< Depth of the slow level wander.
    float detail = 0.5f;    ///< 0 steady bed only, 0.5 both in full, 1 individual sounds only.
    int32_t key = 0;        ///< Tuned scenes: semitones above A, 0..11.
    float lowCutHz = 20.0f; ///< 20 is off.
    float drift = 0.0f;     ///< 0 still .. 1 moves fully from side to side.
    float swell = 0.0f;     ///< 0 steady .. 1 falls to silence at the bottom of each swell.
    float swellSeconds = 8.0f;
    float follow = 0.0f;    ///< 0 always there .. 1 heard only while you play.
};

class Ambience {
public:
    void prepare(double sampleRate);

    /**
     * Adds the surroundings to a stereo block. Skipped entirely while both scenes are off.
     * @param playingLevel  Peak of the instruments in this block, for ducking.
     */
    void process(float* left, float* right, int32_t frames, const AmbienceSettings& s, float playingLevel) noexcept;

    bool active(const AmbienceSettings& s) const noexcept {
        return first_.running(s.scene) || second_.running(s.scene2);
    }

private:
    double fs_ = 48000.0;
    AmbienceScene first_, second_;
    AlignedBuffer sceneL_, sceneR_;
    OnePoleLowpass airL_, airR_;  ///< Air absorption with distance.
    std::array<DcBlocker, 2> lowCutL_{}, lowCutR_{};  ///< Two poles: 12 dB per octave.
    float currentLowCut_ = 0.0f;
    double driftPhase_ = 0.0, swellPhase_ = 0.0;
    float followEnvelope_ = 0.0f;
    Random rng_{0xE70DAull};
    // Per-block rates at the current sample rate (see kAmbienceTunedRate), set in prepare().
    float duckRelease_ = 1.0f, duckSmoothing_ = 0.0f, wanderStep_ = 0.0f;
    float followRise_ = 0.0f, followFall_ = 1.0f;
    double wanderChance_ = 0.0;
    float duckEnvelope_ = 0.0f, duckGain_ = 1.0f;
    float wander_ = 0.0f, wanderTarget_ = 0.0f;
    float currentDistance_ = -1.0f;
    float gain_ = -1.0f;  ///< Last block's gain; negative until the first block.
    float pan_ = 0.0f;    ///< Last block's drift, -1 .. 1.
};

}  // namespace hk

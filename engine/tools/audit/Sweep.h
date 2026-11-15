/**
 * @file Sweep.h
 * @brief What the control audits share: the sound each instrument is judged on, the state a
 *        control needs before it can do anything, the test phrase, and one render of it.
 *
 * `hk_param_audit` asks whether a control reaches the engine at all (an exact null); `hk_audibility`
 * asks whether a listener could hear it. Both must play the same phrase on the same sounds, so a
 * control one of them passes is judged on the same notes by the other.
 */
#pragma once

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

#include "core/Engine.h"
#include "core/Parameters.h"
#include "hk_engine.h"

namespace hk::audit {

using ParamId = hk::ParamId;

inline constexpr double kFs = 48000.0;
inline constexpr double kPhraseSeconds = 3.0;  ///< The phrase alone; its last notes start at 2.8 s.

/** What is played: the phrase, or one chord held, which shows what moves in a steady sound. */
enum class Stimulus { Phrase, Held };

/** Values to set before rendering, on top of the preset. */
using Overrides = std::vector<std::pair<ParamId, float>>;

/** The sound each instrument is judged on. */
struct InstrumentContext {
    uint32_t mask;
    const char* name;
    const char* preset;
};
extern const std::array<InstrumentContext, 8> kInstruments;

/** A stereo render, kept as the engine produced it: each block's left samples, then its right. */
struct Audio {
    std::vector<float> samples;
};

/** State a control needs before it can do anything (a rate with its effect off does nothing). */
Overrides prerequisites(ParamId id, uint32_t instrument);

/** Part of the patch rather than of a part, so these stay on Main. */
bool isShared(const hk::ParamSpec& spec);

/** Plays the phrase: a chord, a release, the pedal, staccato notes and a fast run; then `seconds` in all. */
void playPhrase(hk::Engine& engine, Audio& out, double seconds = kPhraseSeconds);

/** Holds one chord for all but the last half second of `seconds`: tremolo, chorus and vibrato show here.
 *  A drum kit gets each of its pieces struck alone instead. */
void playHeld(hk::Engine& engine, Audio& out, double seconds);

/** Renders the instrument's sound with `overrides` and, if `value` is set, `id` at that value. */
bool render(const InstrumentContext& instrument, int32_t part, const Overrides& overrides, ParamId id, float* value,
            Audio& out, float* heard, double seconds = kPhraseSeconds, Stimulus stimulus = Stimulus::Phrase);

/** The same from a preset index, so any factory preset can be the starting point. */
bool renderPreset(int32_t preset, int32_t part, const Overrides& overrides, ParamId id, float* value, Audio& out,
                  float* heard, double seconds = kPhraseSeconds, Stimulus stimulus = Stimulus::Phrase);

}  // namespace hk::audit

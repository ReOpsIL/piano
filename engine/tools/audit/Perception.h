/**
 * @file Perception.h
 * @brief A rough model of what a listener hears in a render, and of how far two renders differ.
 *
 * `hk_param_audit` compares samples, which catches a control that reaches nothing (an exact null)
 * but says little about hearing. A difference of -45 dB passes there yet nobody hears it, and a
 * control that only moves phase (an LFO's rate, a chorus) makes a large sample difference while
 * sounding the same. This model throws phase away and compares what the ear works with:
 *
 *  - **level**: K-weighted energy of the whole render (loudness JND is about 1 dB). K-weighting
 *    (ITU-R BS.1770) is close to flat above 60 Hz, as the ear is at playing levels;
 *  - **timbre**: the long-term third-octave spectrum with the level change removed, each band
 *    weighted by how far it sits below the loudest band (a band 40 dB down is inaudible);
 *  - **time**: the K-weighted envelope, averaged over ~270 ms, with the level change removed, so a
 *    longer decay, a changed release or a swell shows up even with the same spectrum;
 *
 * Time, texture and motion are judged in each ear on its own and the larger counts: a tremolo that
 * pans keeps the sum of the two sides steady while each side rises and falls.
 *
 *  - **width**: side over mid energy, weighted by how much side there is to hear;
 *  - **texture**: third-octave bands frame by frame (a coarse auditory spectrogram), cells weighted
 *    by how far below the frame's loudest band they sit (simultaneous masking), which catches
 *    modulation, grain and note-order changes the averages hide;
 *  - **pitch**: the strongest spectral peaks of each 85 ms frame, matched between the renders, and
 *    how many cents they moved (weighted by level). Bands are far too coarse for pitch, and the ear
 *    hears about 5 cents: tuning, detune, vibrato and chorus live here;
 *  - **motion**: how fast each band's level fluctuates (its modulation spectrum, in third octaves
 *    from 2 to 25 Hz, after removing the slow shape of the notes). This is what beating, tremolo, chorus
 *    and LFO rates change, and none of the averages above see a change of rate.
 *
 * Each measure is divided by its threshold and the largest gives the `score`: 1 means "just
 * audible" on a careful listen. The thresholds are deliberately on the generous side of published
 * JNDs, so a control flagged as inaudible really is.
 */
#pragma once

#include <array>
#include <vector>

#include "Sweep.h"

namespace hk::audit {

/** Thresholds of "just audible", one per measure (dB, except where noted). */
struct Thresholds {
    float level = 1.0f;    ///< Overall K-weighted level.
    float timbre = 2.0f;   ///< Largest weighted change of one third-octave band, level removed.
    float time = 1.5f;     ///< RMS change of the envelope, level removed.
    float width = 2.0f;    ///< Change of side/mid, at full weight.
    float texture = 3.0f;  ///< Mean weighted change of the spectrogram cells, level removed.
    float pitch = 5.0f;    ///< Mean weighted movement of the strongest peaks, in cents.
    float motion = 1.0f;   ///< Mean weighted change of a band's fluctuation in one modulation band (dB RMS).
};

/** A spectral peak of one pitch frame. */
struct Peak {
    float cents;  ///< Frequency in cents above 1 Hz.
    float db;     ///< Level relative to the frame's strongest peak.
};

/** What a listener could take from one render. */
struct Portrait {
    int frames = 0;
    int bands = 0;
    std::array<std::vector<float>, 2> cells;     ///< Per ear, frames x bands, K-weighted band power in dB.
    std::vector<float> spectrum;   ///< Long-term band power in dB, K-weighted.
    std::array<std::vector<float>, 2> envelope;  ///< Per ear, per-frame K-weighted power in dB, lightly smoothed.
    double levelDb = -200.0;       ///< K-weighted energy of the whole render.
    double centroidHz = 0.0;       ///< Of the long-term K-weighted spectrum.
    double sideToMidDb = -200.0;
    double rms = 0.0;              ///< Unweighted, for the sample null.
    std::vector<float> samples;    ///< The render itself, kept for the sample null.
    std::vector<std::vector<Peak>> peaks;  ///< Per pitch frame, the strongest peaks.
    std::vector<float> peakFrameDb;        ///< Per pitch frame, its strongest peak in dB.
    std::array<std::vector<float>, 2> motion;    ///< Per ear, bands x modulation bands, RMS fluctuation in dB.
};

/** How far two renders differ, measure by measure, and in all. */
struct Difference {
    float level = 0.0f;       ///< dB, signed: b minus a.
    float timbre = 0.0f;
    float time = 0.0f;
    float width = 0.0f;
    float texture = 0.0f;
    float pitch = 0.0f;       ///< Cents.
    float motion = 0.0f;      ///< dB RMS.
    float brightness = 0.0f;  ///< Spectral centroid change in percent, signed.
    float nullDb = -330.0f;   ///< Sample difference relative to the signal, as hk_param_audit has it.
    float score = 0.0f;       ///< Largest measure over its threshold: >= 1 is audible.
    const char* strongest = "";  ///< Which measure gave the score.
};

/** Third-octave band centres the model uses. */
const std::vector<float>& bandCentres();

/** Builds the portrait of a render. */
Portrait portray(const Audio& audio);

/** How far `b` is from `a`, as a listener would judge it. */
Difference compare(const Portrait& a, const Portrait& b, const Thresholds& thresholds);

/** Both stimuli heard: each measure at its larger, and the score from those. */
Difference combine(const Difference& phrase, const Difference& held, const Thresholds& thresholds);

}  // namespace hk::audit

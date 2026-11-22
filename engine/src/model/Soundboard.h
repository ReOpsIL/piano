/**
 * @file Soundboard.h
 * @brief Procedural soundboard impulse responses (bridge force -> radiated sound).
 *
 * The soundboard is what turns the weak vibration of the strings into sound:
 * a 9 mm spruce plate with ribs, ~1.8 m^2, whose hundreds of resonant modes
 * colour every note. We synthesise its transfer function as a sum of decaying
 * modes with plate-like statistics:
 *
 *  - modal density: roughly constant for a plate (~0.06 modes/Hz),
 *    frequencies jittered around a regular grid;
 *  - damping: loss factor rising with frequency, so low modes ring for
 *    ~0.5 s and high modes for a few tens of ms (`resonance` scales it);
 *  - radiation: inefficient below ~100 Hz (4th order), rolled off at high frequencies,
 *    with a tilt controlled by `brightness`;
 *  - a direct (non-modal) radiation path that keeps the response from being
 *    dominated by random modal peaks and dips;
 *  - amplitudes ~ sqrt(decay rate) so that the *steady-state* response is
 *    flat on average (long-ringing modes are not over-weighted);
 *  - two partially correlated amplitude sets give the left/right "microphone"
 *    responses (different positions over the same board).
 *
 * The IRs are transformed into convolution kernels on the worker thread.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "dsp/PartitionedConvolver.h"

namespace hk {

struct SoundboardParams {
    double resonance = 0.5;   ///< 0..1, scales the modal decay times.
    double brightness = 0.0;  ///< -1..1, spectral tilt of the radiation.
    double sizeM = 2.74;      ///< Instrument length: smaller boards have sparser, higher modes.
    /**
     * 0..1, 0.5 neutral. Weight of the board's low-mid range. Higher packs in more modes and lifts
     * them, and lowers the radiation corner. The response stays energy-normalised, so this moves
     * the balance and not the level.
     */
    double fullness = 0.5;
    // Calibration: the board's fitted constants (defaults are the fitted values).
    double lowestModeHz = 38.0;       ///< Lowest resonance of a concert-grand board.
    double modeSpacingHz = 16.0;      ///< Mean spacing of the resonances.
    double radiationCornerHz = 100.0; ///< Below this the board radiates poorly.
    double highRolloffHz = 5500.0;    ///< Top of the radiation.
    double dampingCornerHz = 350.0;   ///< Above this the resonances die faster.
    double lowStereoSpread = 0.5;     ///< Left-right level difference of the low modes.
    /**
     * Build-up of the board's radiation (raised-cosine onset of the impulse response). A real
     * board does not radiate at full strength the instant the bridge is pushed: its modes take a
     * few milliseconds to respond. Without it every note started with a click-like edge (C2 rose
     * in 7.8 ms vs. 15-17 ms for Pianoteq's Model D and 36-54 ms in the recordings).
     */
    double onsetSec = 0.006;
};

/** Stereo soundboard response ready for convolution. Immutable once built. */
struct SoundboardResponse {
    std::unique_ptr<ConvolutionKernel> left;
    std::unique_ptr<ConvolutionKernel> right;
    size_t lengthSamples = 0;
};

/** Synthesises the raw stereo impulse responses (energy-normalised). */
void synthesizeSoundboardIr(const SoundboardParams& params, double sampleRate, std::vector<float>& left,
                            std::vector<float>& right);

/** Builds convolution kernels for the engine block size. Heavy: worker thread only. */
std::unique_ptr<SoundboardResponse> buildSoundboard(const SoundboardParams& params, double sampleRate,
                                                    size_t blockSize);

/** Upper bound of the IR length in samples (used to size the convolver). */
size_t maxSoundboardLength(double sampleRate) noexcept;

}  // namespace hk

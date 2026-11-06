/**
 * @file Microphone.h
 * @brief Where you listen to the piano from: close and bright, or out in the hall.
 *
 * A microphone near the strings hears the hammers and the top end, wide across the stereo field.
 * Further away, air and distance take the highs, the image narrows, and the first bounce off the
 * floor arrives. Moving towards the bass side or the treble side tips the balance between them.
 *
 * These are the audible consequences of moving a microphone rather than a model of the room: the
 * sound stays cheap enough to run on every piano part. At the centre position it changes nothing.
 */
#pragma once

#include <cstdint>

#include "dsp/DelayLine.h"
#include "dsp/Filters.h"

namespace hk {

class Microphone {
public:
    void prepare(double sampleRate);
    void reset() noexcept;

    /** `distance` -1 close ... 1 far, `angle` -1 bass side ... 1 treble side. Once per block. */
    void setPosition(float distance, float angle) noexcept;
    /** Processes a stereo block in place. Does nothing at the centre position. */
    void process(float* left, float* right, int32_t frames) noexcept;

private:
    double fs_ = 48000.0;
    float distance_ = 0.0f, angle_ = 0.0f;
    bool active_ = false;
    Biquad shelfL_, shelfR_, tiltL_, tiltR_;
    DelayLine bounceL_, bounceR_;
    float gain_ = 1.0f, width_ = 1.0f, bounce_ = 0.0f, panL_ = 1.0f, panR_ = 1.0f;
    size_t bounceFrames_ = 1;
};

}  // namespace hk

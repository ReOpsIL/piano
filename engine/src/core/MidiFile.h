/**
 * @file MidiFile.h
 * @brief Reads and writes Standard MIDI Files, and the sequences the engine plays.
 *
 * Takes are written as format 0 at a fixed 120 BPM with 960 ticks per quarter note, which gives
 * half-millisecond timing and keeps bar lines meaningless in a neutral way: a free performance
 * has no tempo of its own. Files from elsewhere may use any tempo map and format 0 or 1; on
 * reading, everything is merged into one time-ordered list.
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/Capture.h"
#include "core/LockFreeQueue.h"

namespace hk {

/** A file's message at its time in seconds. */
struct TimedMessage {
    double seconds = 0.0;
    uint8_t status = 0, data1 = 0, data2 = 0;
};

/** Encodes a take as a Standard MIDI File. */
std::vector<uint8_t> encodeMidiFile(const TimedMidi* messages, size_t count, double sampleRate);

/** Parses a Standard MIDI File. Returns false, leaving `out` empty, if the data is not one. */
bool parseMidiFile(const uint8_t* bytes, size_t length, std::vector<TimedMessage>& out);

/** One event of a sequence, at its frame. */
struct SequenceEvent {
    int64_t frame = 0;
    PerformanceEvent event;
};

/** An immutable, time-ordered list of what the engine should play. */
struct Sequence {
    std::vector<SequenceEvent> events;
    int64_t lengthFrames = 0;
};

/** Converts parsed messages for playback at `sampleRate`, keeping what the engine understands. */
Sequence makeSequence(const std::vector<TimedMessage>& messages, double sampleRate);

}  // namespace hk

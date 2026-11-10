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
    uint8_t part = 0;  ///< 1 + the part its track names with a part marker; 0 for the keys.
};

/**
 * A track that carries the text event `hk:part=NAME` is played by that part alone: `main`,
 * `lower`, `coupled`, `pedal`, `band-guitar`, `band-bass`, `band-drums` or `band-keys`. That is how
 * an arranged take gives each of its tracks a sound of its own. Other programs show the marker as
 * text and play the file as usual. Returns 1 + the part, or 0 if `text` is not a marker.
 */
uint8_t partFromMarker(const char* text, size_t length);

/**
 * Encodes a take as a Standard MIDI File. With `bpm` above 0 the take was played to the click at
 * that tempo, starting on a bar of `beatsPerBar`: the file gets that tempo and meter, so its beats
 * are the click's and it can be written as a score. Otherwise it is free time, at 120.
 */
std::vector<uint8_t> encodeMidiFile(const TimedMidi* messages, size_t count, double sampleRate, double bpm = 0.0,
                                    int32_t beatsPerBar = 4);

/** Parses a Standard MIDI File. Returns false, leaving `out` empty, if the data is not one. */
bool parseMidiFile(const uint8_t* bytes, size_t length, std::vector<TimedMessage>& out);

/**
 * A file as a score needs it: its notes in beats (quarter notes) and seconds, the tempo map that
 * turns one into the other, and its first time and key signatures. A take's band track is left
 * out, as it is from playback.
 */
struct MidiScore {
    struct Note {
        double beat = 0.0, length = 0.0;          ///< Quarter notes from the start.
        double seconds = 0.0, endSeconds = 0.0;
        uint8_t midi = 0, velocity = 0;
        int32_t track = 0, channel = 0;
    };
    struct Tempo {
        double beat = 0.0, seconds = 0.0, bpm = 120.0;
    };
    std::vector<Note> notes;        ///< In order of their start.
    std::vector<Tempo> tempos;      ///< At least one, from beat 0.
    bool hasTempo = false;          ///< The file sets a tempo; without one, 120 is assumed.
    bool hasMeter = false;
    int32_t numerator = 4, denominator = 4;
    bool hasKey = false, minor = false;
    int32_t fifths = 0;             ///< Sharps, or flats when negative.
    double lengthBeats = 0.0;
};

/** Reads a Standard MIDI File as a score. False if the data is not one. */
bool readMidiScore(const uint8_t* bytes, size_t length, MidiScore& score);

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

/**
 * @file MidiParser.h
 * @brief Minimal MIDI 1.0 byte-stream parser for the messages a piano cares about.
 */
#pragma once

#include <cstdint>

namespace hk {

/** Receives decoded messages. */
class MidiHandler {
public:
    virtual ~MidiHandler() = default;
    /** `channel` is 0..15 (MIDI channel 1..16). */
    virtual void onNoteOn(int32_t channel, int32_t note, float velocity) = 0;
    virtual void onNoteOff(int32_t channel, int32_t note) = 0;
    virtual void onController(int32_t controller, float value) = 0;
    virtual void onProgramChange(int32_t program) { (void)program; }
};

/**
 * Parses complete MIDI messages from `bytes` (running status supported within
 * the buffer; system real-time bytes are skipped; SysEx is ignored).
 * Note-on with velocity 0 is reported as note-off. Velocities/controller
 * values are normalised to 0..1.
 */
void parseMidi(const uint8_t* bytes, int32_t length, MidiHandler& handler) noexcept;

}  // namespace hk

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
    /** The pitch wheel on `channel`, -1 (down) to 1 (up), 0 at rest. */
    virtual void onPitchBend(int32_t channel, float value) {
        (void)channel;
        (void)value;
    }
};

/**
 * Parses complete MIDI messages from `bytes` (running status supported within
 * the buffer; system real-time bytes are skipped; SysEx is ignored).
 * Note-on with velocity 0 is reported as note-off. Velocities/controller
 * values are normalised to 0..1.
 */
void parseMidi(const uint8_t* bytes, int32_t length, MidiHandler& handler) noexcept;

/**
 * A pitch-bend message's two data bytes (least significant first) as -1..1, 0 at the centre
 * (8192). The halves are scaled apart, so both ends of the wheel reach a full bend.
 */
inline float pitchBendValue(uint8_t lsb, uint8_t msb) noexcept {
    const int32_t raw = ((msb & 0x7F) << 7 | (lsb & 0x7F)) - 8192;
    return raw >= 0 ? static_cast<float>(raw) / 8191.0f : static_cast<float>(raw) / 8192.0f;
}

/** The two data bytes (least significant first) of a pitch-bend message for `value` -1..1. */
inline void pitchBendBytes(float value, uint8_t& lsb, uint8_t& msb) noexcept {
    const float v = value < -1.0f ? -1.0f : (value > 1.0f ? 1.0f : value);
    const auto raw = static_cast<int32_t>(8192.0f + v * (v >= 0.0f ? 8191.0f : 8192.0f) + (v >= 0.0f ? 0.5f : -0.5f));
    lsb = static_cast<uint8_t>(raw & 0x7F);
    msb = static_cast<uint8_t>((raw >> 7) & 0x7F);
}

}  // namespace hk

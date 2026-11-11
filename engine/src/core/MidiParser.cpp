/**
 * @file MidiParser.cpp
 * @brief MIDI 1.0 parsing.
 */
#include "core/MidiParser.h"

namespace hk {

void parseMidi(const uint8_t* bytes, int32_t length, MidiHandler& handler) noexcept {
    if (bytes == nullptr) return;
    uint8_t status = 0;
    uint8_t data[2] = {0, 0};
    int32_t needed = 0, have = 0;
    bool inSysEx = false;

    for (int32_t i = 0; i < length; ++i) {
        const uint8_t b = bytes[i];
        if (b >= 0xF8) continue;  // real-time messages may appear anywhere
        if (inSysEx) {
            if (b == 0xF7) inSysEx = false;
            continue;
        }
        if (b & 0x80) {
            if (b == 0xF0) {
                inSysEx = true;
                status = 0;
                continue;
            }
            if (b >= 0xF0) {  // other system common: not used, cancel running status
                status = 0;
                continue;
            }
            status = b;
            have = 0;
            const uint8_t type = status & 0xF0;
            needed = (type == 0xC0 || type == 0xD0) ? 1 : 2;
            continue;
        }
        if (status == 0) continue;  // data byte without status
        data[have++] = b;
        if (have < needed) continue;
        if ((status & 0xF0) == 0xC0) {
            have = 0;
            handler.onProgramChange(data[0]);
            continue;
        }
        have = 0;  // running status: next data bytes reuse `status`

        switch (status & 0xF0) {
            case 0x90:
                if (data[1] == 0) handler.onNoteOff(status & 0x0F, data[0]);
                else handler.onNoteOn(status & 0x0F, data[0], static_cast<float>(data[1]) / 127.0f);
                break;
            case 0x80:
                handler.onNoteOff(status & 0x0F, data[0]);
                break;
            case 0xB0:
                handler.onController(data[0], static_cast<float>(data[1]) / 127.0f);
                break;
            case 0xE0:
                handler.onPitchBend(status & 0x0F, pitchBendValue(data[0], data[1]));
                break;
            default:
                break;
        }
    }
}

}  // namespace hk

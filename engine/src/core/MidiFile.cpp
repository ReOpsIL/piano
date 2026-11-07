/**
 * @file MidiFile.cpp
 * @brief Standard MIDI File reader and writer.
 */
#include "core/MidiFile.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string_view>

namespace hk {
namespace {

constexpr uint16_t kTicksPerQuarter = 960;
constexpr uint32_t kMicrosPerQuarter = 500000;  // 120 BPM
constexpr uint8_t kMorphController = 16;
/** The track a take keeps the band's notes in. Playback here leaves it out: the keys only. */
constexpr std::string_view kBandTrackName = "Hammerklavier Band";

void put16(std::vector<uint8_t>& out, uint32_t value) {
    out.push_back(static_cast<uint8_t>(value >> 8));
    out.push_back(static_cast<uint8_t>(value));
}

void put32(std::vector<uint8_t>& out, uint32_t value) {
    put16(out, value >> 16);
    put16(out, value & 0xFFFF);
}

void putVariableLength(std::vector<uint8_t>& out, uint32_t value) {
    std::array<uint8_t, 5> bytes{};
    size_t n = 0;
    bytes[n++] = static_cast<uint8_t>(value & 0x7F);
    while ((value >>= 7) != 0) bytes[n++] = static_cast<uint8_t>((value & 0x7F) | 0x80);
    while (n > 0) out.push_back(bytes[--n]);
}

/** Cursor over untrusted bytes: every read is bounds-checked. */
struct Reader {
    const uint8_t* data;
    size_t length;
    size_t position = 0;
    bool failed = false;

    uint8_t byte() {
        if (position >= length) {
            failed = true;
            return 0;
        }
        return data[position++];
    }
    uint32_t be(int bytes) {
        uint32_t value = 0;
        for (int i = 0; i < bytes; ++i) value = (value << 8) | byte();
        return value;
    }
    uint32_t variableLength() {
        uint32_t value = 0;
        for (int i = 0; i < 4; ++i) {
            const uint8_t b = byte();
            value = (value << 7) | (b & 0x7F);
            if ((b & 0x80) == 0) return value;
        }
        failed = true;
        return value;
    }
    void skip(size_t count) {
        if (count > length - std::min(position, length)) {
            failed = true;
            position = length;
        } else {
            position += count;
        }
    }
};

/** A message at its tick, before the tempo map is known. */
struct TickMessage {
    uint64_t tick;
    size_t order;  ///< Keeps same-tick messages in file order.
    uint8_t status, data1, data2;
};

int dataBytes(uint8_t status) {
    switch (status & 0xF0) {
        case 0xC0:
        case 0xD0: return 1;
        default: return 2;
    }
}

/** Reads one track; tempo changes go to `tempos` (tick -> microseconds per quarter). */
bool readTrack(Reader& r, size_t end, std::vector<TickMessage>& out, std::map<uint64_t, uint32_t>& tempos) {
    uint64_t tick = 0;
    uint8_t running = 0;
    const size_t first = out.size();
    while (r.position < end && !r.failed) {
        tick += r.variableLength();
        uint8_t status = r.byte();
        if (status == 0xFF) {  // meta event
            const uint8_t type = r.byte();
            const uint32_t size = r.variableLength();
            if (type == 0x51 && size == 3) {
                tempos[tick] = r.be(3);
            } else if (type == 0x03 && size == kBandTrackName.size() && r.length - r.position >= size &&
                       std::string_view(reinterpret_cast<const char*>(r.data + r.position), size) == kBandTrackName) {
                // A take's band: heard in the take's audio, and left to other programs here. The
                // caller moves on to the next track.
                out.resize(first);
                return true;
            } else {
                r.skip(size);
            }
            if (type == 0x2F) break;  // end of track
            continue;
        }
        if (status == 0xF0 || status == 0xF7) {  // SysEx
            r.skip(r.variableLength());
            running = 0;
            continue;
        }
        uint8_t first;
        if (status < 0x80) {  // running status
            if (running == 0) return false;
            first = status;
            status = running;
        } else {
            running = status;
            first = r.byte();
        }
        const uint8_t second = dataBytes(status) == 2 ? r.byte() : 0;
        out.push_back({tick, out.size(), status, first, second});
    }
    return !r.failed;
}

}  // namespace

std::vector<uint8_t> encodeMidiFile(const TimedMidi* messages, size_t count, double sampleRate) {
    // The keys are on channel 1. The band, on the others, gets a track of its own, so the file
    // stays format 0, as it always was, when there is no band in it.
    const auto isBand = [](const TimedMidi& m) { return (m.status & 0x0F) != 0; };
    const bool withBand = std::any_of(messages, messages + count, isBand);

    const double ticksPerSecond = kTicksPerQuarter * 1e6 / kMicrosPerQuarter;
    const auto writeTrack = [&](std::vector<uint8_t> track, bool band) {
        uint64_t previous = 0;
        for (size_t i = 0; i < count; ++i) {
            if (withBand && isBand(messages[i]) != band) continue;
            const auto tick = static_cast<uint64_t>(std::llround(messages[i].frame / sampleRate * ticksPerSecond));
            const uint64_t at = std::max(tick, previous);
            putVariableLength(track, static_cast<uint32_t>(at - previous));
            previous = at;
            track.push_back(messages[i].status);
            track.push_back(messages[i].data1);
            track.push_back(messages[i].data2);
        }
        putVariableLength(track, 0);
        track.push_back(0xFF);
        track.push_back(0x2F);
        track.push_back(0);
        return track;
    };

    std::vector<uint8_t> keys = {0x00, 0xFF, 0x51, 3};  // at time 0, set tempo
    keys.push_back(static_cast<uint8_t>(kMicrosPerQuarter >> 16));
    keys.push_back(static_cast<uint8_t>(kMicrosPerQuarter >> 8));
    keys.push_back(static_cast<uint8_t>(kMicrosPerQuarter));
    std::vector<std::vector<uint8_t>> tracks{writeTrack(keys, false)};
    if (withBand) {
        std::vector<uint8_t> band = {0x00, 0xFF, 0x03, static_cast<uint8_t>(kBandTrackName.size())};
        band.insert(band.end(), kBandTrackName.begin(), kBandTrackName.end());
        tracks.push_back(writeTrack(band, true));
    }

    std::vector<uint8_t> file;
    file.insert(file.end(), {'M', 'T', 'h', 'd'});
    put32(file, 6);
    put16(file, withBand ? 1 : 0);  // format 0, or 1 with the band beside the keys
    put16(file, static_cast<uint32_t>(tracks.size()));
    put16(file, kTicksPerQuarter);
    for (const std::vector<uint8_t>& track : tracks) {
        file.insert(file.end(), {'M', 'T', 'r', 'k'});
        put32(file, static_cast<uint32_t>(track.size()));
        file.insert(file.end(), track.begin(), track.end());
    }
    return file;
}

bool parseMidiFile(const uint8_t* bytes, size_t length, std::vector<TimedMessage>& out) {
    out.clear();
    if (bytes == nullptr || length < 14) return false;
    Reader r{bytes, length};
    if (r.be(4) != 0x4D546864 /* MThd */) return false;
    const uint32_t headerSize = r.be(4);
    const uint32_t format = r.be(2);
    const uint32_t tracks = r.be(2);
    const uint32_t division = r.be(2);
    if (r.failed || headerSize < 6 || format > 1 || division == 0 || (division & 0x8000) != 0) return false;
    r.skip(headerSize - 6);

    std::vector<TickMessage> messages;
    std::map<uint64_t, uint32_t> tempos;
    for (uint32_t t = 0; t < tracks && !r.failed; ++t) {
        const uint32_t tag = r.be(4);
        const uint32_t size = r.be(4);
        if (r.failed) break;
        const size_t end = std::min(length, r.position + size);
        if (tag == 0x4D54726B /* MTrk */) {
            if (!readTrack(r, end, messages, tempos)) return false;
        }
        r.position = end;  // skips unknown chunks, and any bytes a track left behind
    }
    if (r.failed) return false;

    std::stable_sort(messages.begin(), messages.end(),
                     [](const TickMessage& a, const TickMessage& b) { return a.tick < b.tick; });

    // Walk the tempo map alongside the messages, accumulating seconds.
    double seconds = 0.0;
    uint64_t lastTick = 0;
    uint32_t tempo = kMicrosPerQuarter;
    auto nextTempo = tempos.begin();
    const auto advance = [&](uint64_t tick) {
        seconds += static_cast<double>(tick - lastTick) * tempo * 1e-6 / division;
        lastTick = tick;
    };
    out.reserve(messages.size());
    for (const TickMessage& m : messages) {
        while (nextTempo != tempos.end() && nextTempo->first <= m.tick) {
            advance(nextTempo->first);
            tempo = nextTempo->second;
            ++nextTempo;
        }
        advance(m.tick);
        out.push_back({seconds, m.status, m.data1, m.data2});
    }
    return true;
}

Sequence makeSequence(const std::vector<TimedMessage>& messages, double sampleRate) {
    Sequence sequence;
    sequence.events.reserve(messages.size());
    for (const TimedMessage& m : messages) {
        const auto frame = static_cast<int64_t>(std::llround(m.seconds * sampleRate));
        sequence.lengthFrames = std::max(sequence.lengthFrames, frame);
        const uint8_t kind = m.status & 0xF0;
        const float value = static_cast<float>(m.data2) / 127.0f;
        const auto add = [&](PerformanceEvent::Type type, uint8_t index, float v) {
            sequence.events.push_back({frame, PerformanceEvent{type, index, v}});
        };
        if ((kind == 0x90 || kind == 0x80) && m.data1 >= 21 && m.data1 <= 108) {
            const auto key = static_cast<uint8_t>(m.data1 - 21);
            if (kind == 0x90 && m.data2 > 0) {
                add(PerformanceEvent::Type::NoteOn, key, value);
            } else {
                add(PerformanceEvent::Type::NoteOff, key, 0.0f);
            }
        } else if (kind == 0xB0) {
            switch (m.data1) {
                case 11: add(PerformanceEvent::Type::Expression, 0, value); break;
                case kMorphController: add(PerformanceEvent::Type::Morph, 0, value); break;
                case 64: add(PerformanceEvent::Type::Pedal, 0, value); break;
                case 66: add(PerformanceEvent::Type::Pedal, 1, value); break;
                case 67: add(PerformanceEvent::Type::Pedal, 2, value); break;
                default: break;
            }
        }
    }
    return sequence;
}

}  // namespace hk

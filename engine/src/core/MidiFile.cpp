/**
 * @file MidiFile.cpp
 * @brief Standard MIDI File reader and writer.
 */
#include "core/MidiFile.h"
#include "core/MidiParser.h"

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
    int32_t track = 0;
    uint8_t part = 0;  ///< From the track's part marker; 0 for the keys.
};

/** What a score needs from a file's meta events, besides the tempo. */
struct TrackMeta {
    bool hasMeter = false, hasKey = false, minor = false;
    uint64_t meterTick = 0;
    int32_t numerator = 4, denominator = 4, fifths = 0;
};

int dataBytes(uint8_t status) {
    switch (status & 0xF0) {
        case 0xC0:
        case 0xD0: return 1;
        default: return 2;
    }
}

/** Reads one track; tempo changes go to `tempos` (tick -> microseconds per quarter). */
bool readTrack(Reader& r, size_t end, std::vector<TickMessage>& out, std::map<uint64_t, uint32_t>& tempos,
               int32_t track = 0, TrackMeta* meta = nullptr) {
    uint64_t tick = 0;
    uint8_t running = 0;
    const size_t first = out.size();
    uint8_t part = 0;
    while (r.position < end && !r.failed) {
        tick += r.variableLength();
        uint8_t status = r.byte();
        if (status == 0xFF) {  // meta event
            const uint8_t type = r.byte();
            const uint32_t size = r.variableLength();
            if (type == 0x51 && size == 3) {
                tempos[tick] = r.be(3);
            } else if (meta != nullptr && type == 0x58 && size >= 2 && (!meta->hasMeter || tick < meta->meterTick)) {
                // The first time signature: a score keeps one meter.
                meta->hasMeter = true;
                meta->meterTick = tick;
                meta->numerator = std::max<int32_t>(r.byte(), 1);
                meta->denominator = 1 << std::min<int32_t>(r.byte(), 5);
                r.skip(size - 2);
            } else if (meta != nullptr && type == 0x59 && size == 2 && !meta->hasKey) {
                meta->hasKey = true;
                meta->fifths = std::clamp<int32_t>(static_cast<int8_t>(r.byte()), -7, 7);
                meta->minor = r.byte() != 0;
            } else if (type == 0x03 && size == kBandTrackName.size() && r.length - r.position >= size &&
                       std::string_view(reinterpret_cast<const char*>(r.data + r.position), size) == kBandTrackName) {
                // A take's band: heard in the take's audio, and left to other programs here. The
                // caller moves on to the next track.
                out.resize(first);
                return true;
            } else if (type == 0x01 && r.length - r.position >= size &&
                       partFromMarker(reinterpret_cast<const char*>(r.data + r.position), size) != 0) {
                part = partFromMarker(reinterpret_cast<const char*>(r.data + r.position), size);
                r.skip(size);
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
        out.push_back({tick, out.size(), status, first, second, track});
    }
    // The marker names the part for the whole track, wherever in it the marker stands.
    for (size_t i = first; i < out.size(); ++i) out[i].part = part;
    return !r.failed;
}

}  // namespace

uint8_t partFromMarker(const char* text, size_t length) {
    static constexpr std::string_view kPrefix = "hk:part=";
    static constexpr std::array<std::string_view, 8> kNames = {
        "main", "lower", "coupled", "pedal", "band-guitar", "band-bass", "band-drums", "band-keys"};
    if (text == nullptr) return 0;
    std::string_view marker(text, length);
    while (!marker.empty() && (marker.back() == ' ' || marker.back() == '\0')) marker.remove_suffix(1);
    if (marker.substr(0, kPrefix.size()) != kPrefix) return 0;
    marker.remove_prefix(kPrefix.size());
    for (size_t i = 0; i < kNames.size(); ++i) {
        if (marker == kNames[i]) return static_cast<uint8_t>(i + 1);
    }
    return 0;
}

std::vector<uint8_t> encodeMidiFile(const TimedMidi* messages, size_t count, double sampleRate, double bpm,
                                    int32_t beatsPerBar) {
    // The keys are on channel 1. The band, on the others, gets a track of its own, so the file
    // stays format 0, as it always was, when there is no band in it.
    const auto isBand = [](const TimedMidi& m) { return (m.status & 0x0F) != 0; };
    const bool withBand = std::any_of(messages, messages + count, isBand);

    // Played to the click, the file keeps the click's tempo, so its beats are the ones played to.
    const bool inTime = std::isfinite(bpm) && bpm >= 20.0 && bpm <= 400.0;
    const auto micros = inTime ? static_cast<uint32_t>(std::lround(60e6 / bpm)) : kMicrosPerQuarter;
    const double ticksPerSecond = kTicksPerQuarter * 1e6 / micros;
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
    keys.push_back(static_cast<uint8_t>(micros >> 16));
    keys.push_back(static_cast<uint8_t>(micros >> 8));
    keys.push_back(static_cast<uint8_t>(micros));
    if (inTime) {  // and the meter, in quarter notes, with the usual 24 clocks and 8 32nds a beat
        keys.insert(keys.end(), {0x00, 0xFF, 0x58, 4, static_cast<uint8_t>(std::clamp(beatsPerBar, 1, 12)), 2, 24, 8});
    }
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
        out.push_back({seconds, m.status, m.data1, m.data2, m.part});
    }
    return true;
}

bool readMidiScore(const uint8_t* bytes, size_t length, MidiScore& score) {
    score = {};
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
    TrackMeta meta;
    for (uint32_t t = 0; t < tracks && !r.failed; ++t) {
        const uint32_t tag = r.be(4);
        const uint32_t size = r.be(4);
        if (r.failed) break;
        const size_t end = std::min(length, r.position + size);
        if (tag == 0x4D54726B /* MTrk */) {
            if (!readTrack(r, end, messages, tempos, static_cast<int32_t>(t), &meta)) return false;
        }
        r.position = end;
    }
    if (r.failed) return false;
    std::stable_sort(messages.begin(), messages.end(),
                     [](const TickMessage& a, const TickMessage& b) { return a.tick < b.tick; });

    // The tempo map, in beats and seconds, so a time in either can be found in the other.
    const double perBeat = static_cast<double>(division);
    score.hasTempo = !tempos.empty();
    if (tempos.empty() || tempos.begin()->first != 0) tempos[0] = kMicrosPerQuarter;
    double seconds = 0.0;
    uint64_t lastTick = 0;
    uint32_t lastTempo = tempos.begin()->second;
    for (const auto& [tick, micros] : tempos) {
        seconds += static_cast<double>(tick - lastTick) * lastTempo * 1e-6 / perBeat;
        score.tempos.push_back({static_cast<double>(tick) / perBeat, seconds, 60e6 / static_cast<double>(micros)});
        lastTick = tick;
        lastTempo = micros;
    }
    const auto secondsAt = [&](double beat) {
        const MidiScore::Tempo* at = &score.tempos.front();
        for (const MidiScore::Tempo& tempo : score.tempos) {
            if (tempo.beat > beat) break;
            at = &tempo;
        }
        return at->seconds + (beat - at->beat) * 60.0 / at->bpm;
    };

    score.hasMeter = meta.hasMeter;
    score.numerator = meta.numerator;
    score.denominator = meta.denominator;
    score.hasKey = meta.hasKey;
    score.fifths = meta.fifths;
    score.minor = meta.minor;

    // Pair each key's ons and offs, first in first out, per channel.
    std::map<int32_t, std::vector<size_t>> open;
    double last = 0.0;
    for (const TickMessage& m : messages) {
        const uint8_t kind = m.status & 0xF0;
        const double beat = static_cast<double>(m.tick) / perBeat;
        last = std::max(last, beat);
        if (kind != 0x90 && kind != 0x80) continue;
        const int32_t key = (m.status & 0x0F) * 128 + m.data1;
        if (kind == 0x90 && m.data2 > 0) {
            open[key].push_back(score.notes.size());
            score.notes.push_back({beat, 0.0, 0.0, 0.0, m.data1, m.data2, m.track, m.status & 0x0F});
        } else if (auto found = open.find(key); found != open.end() && !found->second.empty()) {
            MidiScore::Note& note = score.notes[found->second.front()];
            note.length = beat - note.beat;
            found->second.erase(found->second.begin());
        }
    }
    for (auto& [key, waiting] : open) {
        for (const size_t index : waiting) score.notes[index].length = last - score.notes[index].beat;
    }
    for (MidiScore::Note& note : score.notes) {
        note.seconds = secondsAt(note.beat);
        note.endSeconds = secondsAt(note.beat + note.length);
    }
    score.lengthBeats = last;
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
            sequence.events.push_back({frame, PerformanceEvent{type, index, v, m.part}});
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
        } else if (kind == 0xE0) {
            add(PerformanceEvent::Type::PitchBend, 0, pitchBendValue(m.data1, m.data2));
        }
    }
    return sequence;
}

}  // namespace hk

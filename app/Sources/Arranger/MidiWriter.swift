import Foundation

/// Writes an arrangement as a Standard MIDI File, format 1: a first track with the title, tempo,
/// meter and key, then one track a track of the arrangement, each on a channel of its own.
///
/// A track meant for one keyboard part carries the text event `hk:part=NAME`, which tells the
/// engine's player to give its notes to that part alone (see `hk_engine_player_load`). Other
/// programs show it as text and play the file as usual, with each track on its own channel and
/// drums on channel 10.
public enum MidiWriter {
    public static let ticksPerBeat = 960

    public static func data(for arrangement: Arrangement) -> Data {
        var tracks: [[UInt8]] = []

        var head: [UInt8] = []
        meta(&head, 0x03, Array(arrangement.title.utf8.prefix(120)))
        let micros = Int((60_000_000 / min(max(arrangement.tempo, 20), 400)).rounded())
        meta(&head, 0x51, [UInt8((micros >> 16) & 0xFF), UInt8((micros >> 8) & 0xFF), UInt8(micros & 0xFF)])
        let unitPower = UInt8(log2(Double(arrangement.meter.unit)).rounded())
        meta(&head, 0x58, [UInt8(arrangement.meter.beats), unitPower, 24, 8])
        let fifths = arrangement.key.fifths
        let minor: UInt8 = [.minor, .harmonicMinor, .melodicMinor].contains(arrangement.key.mode) ? 1 : 0
        meta(&head, 0x59, [UInt8(bitPattern: Int8(fifths)), minor])
        endTrack(&head)
        tracks.append(head)

        var channel = 0
        for track in arrangement.tracks {
            let ch: Int
            if track.isDrums {
                ch = 9
            } else {
                if channel == 9 { channel += 1 }
                ch = channel % 16
                channel += 1
            }
            tracks.append(trackBytes(track, channel: UInt8(ch)))
        }

        var file: [UInt8] = Array("MThd".utf8)
        put32(&file, 6)
        put16(&file, 1)
        put16(&file, tracks.count)
        put16(&file, ticksPerBeat)
        for track in tracks {
            file += Array("MTrk".utf8)
            put32(&file, track.count)
            file += track
        }
        return Data(file)
    }

    private static func trackBytes(_ track: Track, channel: UInt8) -> [UInt8] {
        var bytes: [UInt8] = []
        meta(&bytes, 0x03, Array(track.name.utf8.prefix(120)))
        if let marker = track.target.marker { meta(&bytes, 0x01, Array(marker.utf8)) }

        // Offs before ons at the same tick, so a repeated note is released and struck again.
        struct Event {
            var tick: Int
            var order: Int
            var bytes: [UInt8]
        }
        var events: [Event] = []
        func tick(_ beat: Double) -> Int { max(0, Int((beat * Double(ticksPerBeat)).rounded())) }
        for note in track.notes where (0...127).contains(note.midi) && note.length > 0 {
            let on = tick(note.beat)
            let off = max(tick(note.end), on + 1)
            let velocity = UInt8(min(max(note.velocity, 1), 127))
            events.append(Event(tick: on, order: 2, bytes: [0x90 | channel, UInt8(note.midi), velocity]))
            events.append(Event(tick: off, order: 1, bytes: [0x80 | channel, UInt8(note.midi), 0]))
        }
        for span in track.sustain where span.end > span.start {
            events.append(Event(tick: tick(span.start), order: 0, bytes: [0xB0 | channel, 64, 127]))
            events.append(Event(tick: tick(span.end), order: 0, bytes: [0xB0 | channel, 64, 0]))
        }
        events.sort { $0.tick != $1.tick ? $0.tick < $1.tick : $0.order < $1.order }
        var previous = 0
        for event in events {
            variableLength(&bytes, event.tick - previous)
            previous = event.tick
            bytes += event.bytes
        }
        endTrack(&bytes)
        return bytes
    }

    private static func meta(_ bytes: inout [UInt8], _ type: UInt8, _ payload: [UInt8]) {
        bytes += [0x00, 0xFF, type]
        variableLength(&bytes, payload.count)
        bytes += payload
    }

    private static func endTrack(_ bytes: inout [UInt8]) {
        bytes += [0x00, 0xFF, 0x2F, 0x00]
    }

    private static func variableLength(_ bytes: inout [UInt8], _ value: Int) {
        var value = max(0, min(value, 0x0FFF_FFFF))
        var buffer: [UInt8] = [UInt8(value & 0x7F)]
        value >>= 7
        while value > 0 {
            buffer.append(UInt8((value & 0x7F) | 0x80))
            value >>= 7
        }
        bytes += buffer.reversed()
    }

    private static func put16(_ bytes: inout [UInt8], _ value: Int) {
        bytes += [UInt8((value >> 8) & 0xFF), UInt8(value & 0xFF)]
    }

    private static func put32(_ bytes: inout [UInt8], _ value: Int) {
        put16(&bytes, (value >> 16) & 0xFFFF)
        put16(&bytes, value & 0xFFFF)
    }
}

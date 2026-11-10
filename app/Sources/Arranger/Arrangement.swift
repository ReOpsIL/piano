import Foundation

/// A piece of music as tracks of notes, in beats: what the assistant writes, changes and turns
/// into a take.
///
/// Time is in quarter-note beats from the start, whatever the meter, so 6/8 has three beats a bar.
/// An arrangement is plain data: the engine never sees it, only the MIDI file written from it
/// (`MidiWriter`), so a bad arrangement can make a bad file but never a click.
public struct Arrangement: Codable, Equatable, Sendable {
    public var title: String
    /// Beats (quarter notes) per minute.
    public var tempo: Double
    public var meter: Meter
    public var key: Key
    public var tracks: [Track]
    /// Chord symbols, in order of their beat. Used to write accompaniment and to set up the band.
    public var chords: [ChordChange]
    /// Where it came from, for the player: "Transcribed from Score.png".
    public var source: String?

    public init(title: String = "Untitled", tempo: Double = 100, meter: Meter = Meter(), key: Key = Key(),
                tracks: [Track] = [], chords: [ChordChange] = [], source: String? = nil) {
        self.title = title
        self.tempo = tempo
        self.meter = meter
        self.key = key
        self.tracks = tracks
        self.chords = chords
        self.source = source
    }

    /// Quarter-note beats in one bar.
    public var beatsPerBar: Double { meter.beatsPerBar }

    /// Where the last note ends, in beats.
    public var lengthBeats: Double {
        tracks.flatMap(\.notes).map(\.end).max() ?? 0
    }

    /// Whole bars needed to hold every note.
    public var barCount: Int {
        max(1, Int((lengthBeats / beatsPerBar - 1e-6).rounded(.up)))
    }

    public var lengthSeconds: Double { lengthBeats * 60 / max(tempo, 1) }

    public var noteCount: Int { tracks.reduce(0) { $0 + $1.notes.count } }

    /// The track with this name, ignoring case and spaces.
    public func trackIndex(named name: String) -> Int? {
        let wanted = Self.fold(name)
        return tracks.firstIndex { Self.fold($0.name) == wanted }
            ?? tracks.firstIndex { Self.fold($0.name).contains(wanted) }
    }

    static func fold(_ text: String) -> String {
        text.lowercased().filter { !$0.isWhitespace && $0 != "-" && $0 != "_" }
    }
}

/// A time signature.
public struct Meter: Codable, Equatable, Sendable {
    public var beats: Int
    public var unit: Int

    public init(beats: Int = 4, unit: Int = 4) {
        self.beats = min(max(beats, 1), 32)
        self.unit = [1, 2, 4, 8, 16, 32].contains(unit) ? unit : 4
    }

    /// Reads "3/4" or "6/8".
    public init?(text: String) {
        let parts = text.split(separator: "/").map { Int($0.trimmingCharacters(in: .whitespaces)) }
        guard parts.count == 2, let beats = parts[0], let unit = parts[1], beats > 0,
              [1, 2, 4, 8, 16, 32].contains(unit) else { return nil }
        self.init(beats: beats, unit: unit)
    }

    public var beatsPerBar: Double { Double(beats) * 4 / Double(unit) }
    public var text: String { "\(beats)/\(unit)" }
}

/// A key: a tonic and a mode.
public struct Key: Codable, Equatable, Sendable {
    public var tonic: Int
    public var mode: Mode

    public init(tonic: Int = 0, mode: Mode = .major) {
        self.tonic = ((tonic % 12) + 12) % 12
        self.mode = mode
    }

    /// Reads "D minor", "Dm", "F# major", "Bb", "E dorian".
    public init?(text: String) {
        var rest = Substring(text.trimmingCharacters(in: .whitespaces))
        guard let letter = rest.first, let natural = Pitch.naturals[Character(letter.uppercased())] else { return nil }
        rest = rest.dropFirst()
        var tonic = natural
        while let next = rest.first, let shift = Pitch.accidentals[next] {
            tonic += shift
            rest = rest.dropFirst()
        }
        let word = rest.trimmingCharacters(in: .whitespaces).lowercased()
        if word.isEmpty || word == "maj" || word == "major" {
            self.init(tonic: tonic, mode: .major)
        } else if word == "m" || word == "min" || word == "minor" || word == "-" {
            self.init(tonic: tonic, mode: .minor)
        } else if let mode = Mode.allCases.first(where: { $0.rawValue == word || $0.title.lowercased() == word }) {
            self.init(tonic: tonic, mode: mode)
        } else {
            return nil
        }
    }

    /// Sharps, or flats when negative, in the key signature (of the relative major or minor).
    public var fifths: Int {
        let major = ((relativeMajor % 12) + 12) % 12
        let table = [0: 0, 7: 1, 2: 2, 9: 3, 4: 4, 11: 5, 6: 6, 1: -5, 8: -4, 3: -3, 10: -2, 5: -1]
        return table[major] ?? 0
    }

    /// Spell with flats in flat keys, else sharps.
    public var prefersFlats: Bool { fifths < 0 }

    /// The key a signature names: `fifths` sharps (or flats), major or minor.
    public static func fromSignature(fifths: Int, minor: Bool) -> Key {
        let major = ((fifths * 7) % 12 + 12) % 12
        return minor ? Key(tonic: major + 9, mode: .minor) : Key(tonic: major, mode: .major)
    }

    public var text: String {
        Pitch.name(ofPitchClass: tonic, flats: prefersFlats) + " " + mode.title.lowercased()
    }

    /// The pitch classes of the scale, from the tonic.
    public var scale: [Int] { mode.steps.map { (tonic + $0) % 12 } }
}

/// Scales a key can have.
public enum Mode: String, Codable, CaseIterable, Sendable {
    case major, minor, dorian, phrygian, lydian, mixolydian, locrian
    case harmonicMinor = "harmonic minor"
    case melodicMinor = "melodic minor"

    public var title: String {
        switch self {
        case .harmonicMinor: "Harmonic minor"
        case .melodicMinor: "Melodic minor"
        default: rawValue.prefix(1).uppercased() + rawValue.dropFirst()
        }
    }

    /// Semitones of each degree above the tonic.
    public var steps: [Int] {
        switch self {
        case .major: [0, 2, 4, 5, 7, 9, 11]
        case .minor: [0, 2, 3, 5, 7, 8, 10]
        case .dorian: [0, 2, 3, 5, 7, 9, 10]
        case .phrygian: [0, 1, 3, 5, 7, 8, 10]
        case .lydian: [0, 2, 4, 6, 7, 9, 11]
        case .mixolydian: [0, 2, 4, 5, 7, 9, 10]
        case .locrian: [0, 1, 3, 5, 6, 8, 10]
        case .harmonicMinor: [0, 2, 3, 5, 7, 8, 11]
        case .melodicMinor: [0, 2, 3, 5, 7, 9, 11]
        }
    }
}

extension Key {
    /// The relative major's tonic, which sets the key signature.
    var relativeMajor: Int {
        switch mode {
        case .major: tonic
        case .minor, .harmonicMinor, .melodicMinor: tonic + 3
        case .dorian: tonic - 2
        case .phrygian: tonic - 4
        case .lydian: tonic - 5
        case .mixolydian: tonic - 7
        case .locrian: tonic - 11
        }
    }
}

/// Who plays a track: the keys (as if played, through the splits and layers) or one keyboard part.
public enum PartTarget: String, Codable, CaseIterable, Sendable {
    case keys, main, coupled, lower, pedal

    /// The engine's part marker for the track, or nil for the keys.
    public var marker: String? { self == .keys ? nil : "hk:part=\(rawValue)" }
}

/// One note, in beats.
public struct Note: Codable, Equatable, Hashable, Sendable {
    public var beat: Double
    public var length: Double
    /// MIDI note number, 60 = middle C (C4).
    public var midi: Int
    public var velocity: Int

    public init(beat: Double, length: Double, midi: Int, velocity: Int = 80) {
        self.beat = beat
        self.length = length
        self.midi = midi
        self.velocity = velocity
    }

    public var end: Double { beat + length }
}

/// A span the sustain pedal is down.
public struct PedalSpan: Codable, Equatable, Sendable {
    public var start: Double
    public var end: Double

    public init(start: Double, end: Double) {
        self.start = start
        self.end = end
    }
}

/// One track: a line or a hand or an instrument, with the part and sound that play it.
public struct Track: Codable, Equatable, Sendable, Identifiable {
    public var id: UUID
    public var name: String
    public var target: PartTarget
    /// The preset to play it with, by name. Nil leaves the part's sound as it is.
    public var sound: String?
    /// Drum notes (General MIDI drum map), written on channel 10.
    public var isDrums: Bool
    public var notes: [Note]
    public var sustain: [PedalSpan]

    public init(id: UUID = UUID(), name: String, target: PartTarget = .keys, sound: String? = nil,
                isDrums: Bool = false, notes: [Note] = [], sustain: [PedalSpan] = []) {
        self.id = id
        self.name = name
        self.target = target
        self.sound = sound
        self.isDrums = isDrums
        self.notes = notes.sorted(by: Track.order)
        self.sustain = sustain
    }

    /// Notes in order of time, then pitch.
    static func order(_ a: Note, _ b: Note) -> Bool {
        a.beat != b.beat ? a.beat < b.beat : a.midi < b.midi
    }

    mutating func sortNotes() { notes.sort(by: Track.order) }

    /// Lowest and highest notes, or nil if empty.
    public var range: ClosedRange<Int>? {
        guard let low = notes.map(\.midi).min(), let high = notes.map(\.midi).max() else { return nil }
        return low...high
    }
}

/// A chord symbol from a beat on.
public struct ChordChange: Codable, Equatable, Sendable {
    public var beat: Double
    public var symbol: String

    public init(beat: Double, symbol: String) {
        self.beat = beat
        self.symbol = symbol
    }
}

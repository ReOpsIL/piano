/// A MIDI file's notes as a score: two staves, bars, note values, ties and beams, accidentals and
/// chord names. Pure Swift with no dependencies but chord naming, so its tests build in seconds.
///
/// Times inside a score are in units of a twelfth of a quarter note, so both sixteenths (3) and
/// triplet eighths (4) are whole numbers.
public enum ScoreUnits {
    public static let perQuarter = 12
}

/// What a file gives a score.
public struct ScoreInput: Sendable {
    public struct Note: Sendable, Equatable {
        public var beat: Double    // quarter notes from the start
        public var length: Double  // quarter notes
        public var midi: Int
        public var track: Int

        public init(beat: Double, length: Double, midi: Int, track: Int = 0) {
            self.beat = beat
            self.length = length
            self.midi = midi
            self.track = track
        }
    }

    /// A point of the tempo map: from `beat` on, `bpm`, which falls at `seconds`.
    public struct Tempo: Sendable, Equatable {
        public var beat: Double, seconds: Double, bpm: Double

        public init(beat: Double, seconds: Double, bpm: Double) {
            self.beat = beat
            self.seconds = seconds
            self.bpm = bpm
        }
    }

    public var notes: [Note]
    public var tempos: [Tempo]
    /// The file sets a tempo. Without one there is no beat to write it on.
    public var hasTempo: Bool
    /// The time signature, if the file has one.
    public var meter: (numerator: Int, denominator: Int)?
    /// The key signature, if the file has one: sharps (flats when negative), and minor.
    public var key: (fifths: Int, minor: Bool)?

    public init(notes: [Note], tempos: [Tempo] = [Tempo(beat: 0, seconds: 0, bpm: 120)], hasTempo: Bool = true,
                meter: (numerator: Int, denominator: Int)? = (4, 4), key: (fifths: Int, minor: Bool)? = nil) {
        self.notes = notes
        self.tempos = tempos.isEmpty ? [Tempo(beat: 0, seconds: 0, bpm: 120)] : tempos
        self.hasTempo = hasTempo
        self.meter = meter
        self.key = key
    }
}

/// Why a file cannot be shown as a score. It still plays.
public enum ScoreProblem: Equatable, Sendable {
    case noNotes
    /// The file sets no tempo, so there is no beat to write it on.
    case noTempo
    /// Played freely, not to a click: it has a tempo, but its notes keep no beat.
    case playedFreely

    public var message: String {
        switch self {
        case .noNotes: "There are no notes in this file to show."
        case .noTempo: "This file has no tempo, so there is no beat to write it on. It plays as usual."
        case .playedFreely:
            "This take was played freely, without the click, so there is no beat to write it on. It plays as usual. Record with the metronome on to see a take as a score."
        }
    }
}

/// A note value, without its dot.
public enum NoteValue: Int, Sendable, Comparable {
    case sixteenth = 1, eighth, quarter, half, whole

    public static func < (a: NoteValue, b: NoteValue) -> Bool { a.rawValue < b.rawValue }

    /// Beams it takes when it is beamed: 1 for an eighth, 2 for a sixteenth, none from a quarter.
    public var beams: Int {
        switch self {
        case .sixteenth: 2
        case .eighth: 1
        default: 0
        }
    }
}

/// A note of a chord on a staff.
public struct ScoreNote: Sendable, Equatable {
    public var midi: Int
    /// The diatonic step, C0 = 0: seven to an octave.
    public var step: Int
    /// -1 flat, 0 natural, 1 sharp (and ±2 for doubles).
    public var alter: Int
    /// The accidental printed before it, or nil when the key and the bar already say it.
    public var accidental: Int?
    /// Tied to the same note of the next event of its voice.
    public var tiedToNext = false
    /// Carried on from the event before by a tie.
    public var tiedFromPrevious = false
}

/// A chord or a rest, as written.
public struct ScoreEvent: Sendable, Equatable {
    public var start: Int     // units from the start
    public var duration: Int  // units
    public var value: NoteValue
    public var dots: Int
    /// In a triplet: three of these take the time of two.
    public var triplet: Bool
    /// Lowest first; empty for a rest.
    public var notes: [ScoreNote]
    /// A rest filling its bar, drawn as a whole rest in the middle of it.
    public var wholeBar = false

    public var isRest: Bool { notes.isEmpty }
    public var end: Int { start + duration }
}

/// One staff's music: one or two voices. With two, the first has its stems up and the second down.
public struct ScoreStaff: Sendable, Equatable {
    public enum Clef: Sendable { case treble, bass }
    public var clef: Clef
    public var voices: [[ScoreEvent]]

    /// Staff position of a step: 0 is the bottom line, 8 the top line, odd numbers the spaces.
    public func position(ofStep step: Int) -> Int {
        // Bottom lines: E4 (step 30) in the treble clef, G2 (step 18) in the bass.
        step - (clef == .treble ? 30 : 18)
    }
}

/// A chord name above the staff.
public struct ScoreChord: Sendable, Equatable {
    public var start: Int
    public var name: String
    /// Its root's pitch class, 0 (C) to 11.
    public var root: Int

    public init(start: Int, name: String, root: Int) {
        self.start = start
        self.name = name
        self.root = root
    }

    /// The root of a chord name: its letter, and a sharp or flat after it.
    static func root(of name: String) -> Int {
        let naturals: [Character: Int] = ["C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11]
        var characters = name.makeIterator()
        guard let letter = characters.next(), let natural = naturals[letter] else { return 0 }
        switch characters.next() {
        case "♯", "#": return (natural + 1) % 12
        case "♭", "b": return (natural + 11) % 12
        default: return natural
        }
    }
}

public struct Score: Sendable {
    public var numerator: Int
    public var denominator: Int
    public var barUnits: Int
    /// The beat, which beams group by: a quarter, an eighth, or a dotted quarter in 6/8.
    public var beatUnits: Int
    public var fifths: Int
    public var minor: Bool
    public var bars: Int
    public var staves: [ScoreStaff]
    public var chords: [ScoreChord]
    /// Quarter notes (by index) written in triplets.
    public var tripletQuarters: Set<Int>
    public var tempos: [ScoreInput.Tempo]

    public var totalUnits: Int { bars * barUnits }

    /// Where the score is at `seconds` of the file, in units.
    public func units(atSeconds seconds: Double) -> Double {
        var at = tempos[0]
        for tempo in tempos where tempo.seconds <= seconds { at = tempo }
        let beat = at.beat + (seconds - at.seconds) * at.bpm / 60
        return beat * Double(ScoreUnits.perQuarter)
    }

    /// When the score reaches `units`, in seconds of the file.
    public func seconds(atUnits units: Double) -> Double {
        let beat = units / Double(ScoreUnits.perQuarter)
        var at = tempos[0]
        for tempo in tempos where tempo.beat <= beat { at = tempo }
        return at.seconds + (beat - at.beat) * 60 / at.bpm
    }
}

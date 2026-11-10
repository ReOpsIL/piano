/// The open strings of a fretted instrument, lowest first, as MIDI notes.
///
/// Standard guitar (E2 A2 D3 G3 B3 E4) and four-string bass (E1 A1 D2 G2) are the open strings of
/// the engine's guitars and basses (`GuitarInstrument.cpp`, its `Tuning` table), so what the
/// fretboard shows is where the modelled instrument plays. The others are tunings a player
/// reaches for: drop D and DADGAD for open-string drones, open G for slide and Keith-style rhythm,
/// five-string bass for the low B, and the seven-string guitar's low B.
public struct Tuning: Sendable, Hashable, Identifiable {
    /// Stable name for settings.
    public let id: String
    /// The name a player knows.
    public let name: String
    /// Open strings, lowest first.
    public let strings: [Int]
    /// The highest fret the neck has.
    public let highestFret: Int

    public init(id: String, name: String, strings: [Int], highestFret: Int) {
        self.id = id
        self.name = name
        self.strings = strings
        self.highestFret = highestFret
    }

    public var stringCount: Int { strings.count }

    /// A bass: four or five strings, an octave below a guitar's lowest four.
    public var isBass: Bool { strings[0] < 36 && strings.count <= 5 }

    /// Lowest note it plays.
    public var lowest: Int { strings[0] }

    /// Highest note it plays with `frets` frets.
    public func highest(frets: Int) -> Int { (strings.last ?? 0) + frets }

    /// The note of `string` at `fret`.
    public func note(string: Int, fret: Int) -> Int { strings[string] + fret }

    /// The letter names of the open strings, lowest first, for the nut.
    public var stringNames: [String] { strings.map { Self.noteName($0) } }

    /// A note's name without its octave, with sharps as a guitarist reads a fretboard.
    public static func noteName(_ midi: Int) -> String {
        names[((midi % 12) + 12) % 12]
    }

    private static let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]

    // MARK: The tunings

    /// E A D G B E: every guitar of the engine.
    public static let standard = Tuning(id: "standard", name: "Standard (E A D G B E)", strings: [40, 45, 50, 55, 59, 64], highestFret: 22)
    public static let dropD = Tuning(id: "dropD", name: "Drop D (D A D G B E)", strings: [38, 45, 50, 55, 59, 64], highestFret: 22)
    public static let dadgad = Tuning(id: "dadgad", name: "DADGAD", strings: [38, 45, 50, 55, 57, 62], highestFret: 22)
    public static let openG = Tuning(id: "openG", name: "Open G (D G D G B D)", strings: [38, 43, 50, 55, 59, 62], highestFret: 22)
    public static let sevenString = Tuning(id: "seven", name: "7-String (B E A D G B E)", strings: [35, 40, 45, 50, 55, 59, 64], highestFret: 24)
    /// E A D G an octave down: the engine's double bass and electric bass.
    public static let bass = Tuning(id: "bass4", name: "Bass (E A D G)", strings: [28, 33, 38, 43], highestFret: 24)
    public static let fiveStringBass = Tuning(id: "bass5", name: "5-String Bass (B E A D G)", strings: [23, 28, 33, 38, 43], highestFret: 24)

    public static let all: [Tuning] = [standard, dropD, dadgad, openG, sevenString, bass, fiveStringBass]

    /// The tuning saved as `id`, or standard.
    public static func named(_ id: String) -> Tuning { all.first { $0.id == id } ?? standard }

    /// The tuning of one of the engine's guitar types (the Guitar page's Type control, in its
    /// order): Cedar and Spruce Classical, Double Bass, Electric Bass, Dreadnought, Grand
    /// Auditorium, Archtop, Single Coil, Humbucker. The basses are the four-string bass, every
    /// other type standard tuning.
    public static func ofGuitarType(_ type: Int) -> Tuning {
        type == 2 || type == 3 ? bass : standard
    }
}

/// One note under the hand: a string and a fret.
public struct FretPosition: Sendable, Hashable {
    /// String index, 0 = the lowest string.
    public var string: Int
    /// 0 for the open string.
    public var fret: Int
    /// The note it sounds, after any octave shift.
    public var midi: Int
    /// Octaves the note was moved to reach the neck (+1 = up an octave), 0 when it fits as played.
    public var octaveShift: Int
    /// The finger that frets it, 1 (index) to 4 (little), or nil for an open string.
    public var finger: Int?
    /// The fret under the index finger when it is played, or nil when no hand was worked out.
    public var hand: Int?

    public init(string: Int, fret: Int, midi: Int, octaveShift: Int = 0, finger: Int? = nil, hand: Int? = nil) {
        self.string = string
        self.fret = fret
        self.midi = midi
        self.octaveShift = octaveShift
        self.finger = finger
        self.hand = hand
    }

    /// True when the note was moved by octaves to fit the neck.
    public var isTransposed: Bool { octaveShift != 0 }
}

extension Tuning {
    /// Moves `midi` by whole octaves until it lies on the neck (open lowest string to the top
    /// string at `frets`). Returns the note played and the octaves moved.
    public func fitted(_ midi: Int, frets: Int) -> (midi: Int, octaves: Int) {
        var note = midi
        var octaves = 0
        while note < lowest {
            note += 12
            octaves += 1
        }
        while note > highest(frets: frets) {
            note -= 12
            octaves -= 1
        }
        return (note, octaves)
    }

    /// Every place `midi` can be played with frets up to `frets`, lowest string first.
    public func positions(of midi: Int, frets: Int) -> [FretPosition] {
        strings.indices.compactMap { string in
            let fret = midi - strings[string]
            return (0...frets).contains(fret) ? FretPosition(string: string, fret: fret, midi: midi) : nil
        }
    }
}

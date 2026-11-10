/// A chord under the left hand: a fret on each string, or a string not played.
public struct Grip: Sendable, Hashable {
    /// Per string, lowest first: the fret (0 = open), or nil for a string not played.
    public let frets: [Int?]
    /// The notes they sound, per string, or nil.
    public let notes: [Int?]
    /// The chord it grips, when it is one the band knows.
    public var chord: GuitarChord?
    /// The lowest fretted fret, or 0 for a grip of open strings.
    public let lowestFret: Int
    /// The highest fretted fret, or 0.
    public let highestFret: Int
    /// Notes held down: open strings are not counted.
    public let frettedCount: Int

    public init(frets: [Int?], tuning: Tuning, chord: GuitarChord? = nil) {
        self.frets = frets
        self.notes = frets.indices.map { string in frets[string].map { tuning.strings[string] + $0 } }
        self.chord = chord
        var low = Int.max, high = 0, count = 0
        for case let fret? in frets where fret > 0 {
            low = min(low, fret)
            high = max(high, fret)
            count += 1
        }
        lowestFret = count > 0 ? low : 0
        highestFret = high
        frettedCount = count
    }

    /// The notes that sound, low to high.
    public var sounding: [Int] { notes.compactMap { $0 } }

    /// Their pitch classes.
    public var classes: Set<Int> { Set(sounding.map { $0 % 12 }) }

    /// The lowest note that sounds.
    public var bass: Int? { sounding.first }

    /// Frets from the lowest held to the highest, inclusive: 1 for one fret, 4 for a normal hand.
    public var span: Int { frettedCount == 0 ? 0 : highestFret - lowestFret + 1 }

    /// The fret a chord box starts at: 1 when the grip fits the first frets, else its lowest.
    public func boxStart(frets shown: Int = 4) -> Int {
        highestFret <= shown ? 1 : lowestFret
    }

    /// The barre, if the grip needs one: the index finger flat across the lowest fret, from the
    /// lowest string held there to the highest string. A grip needs one when it holds more notes
    /// than four fingers, or three or more strings at its lowest fret. It cannot lie over an open
    /// string, which it would stop.
    public var barre: (fret: Int, from: Int, to: Int)? {
        let low = lowestFret
        guard low > 0 else { return nil }
        var first = -1, last = -1, count = 0
        for string in frets.indices where frets[string] == low {
            if first < 0 { first = string }
            last = string
            count += 1
        }
        guard count >= 2, frettedCount > 4 || count >= 3 else { return nil }
        // Nothing from the first barred string up may be open.
        for string in first..<frets.count where frets[string] == 0 { return nil }
        return (low, first, last)
    }

    /// Fingers it takes: one for a barre, and one for each other fretted note.
    public var fingersNeeded: Int {
        guard let barre else { return frettedCount }
        var count = 1
        for case let fret? in frets where fret > barre.fret { count += 1 }
        return count
    }

    /// A hand can make it: four fingers (a barre counts as one) over at most four frets.
    public var isPlayable: Bool {
        span <= 4 && (frettedCount <= 4 || fingersNeeded <= 4) && notes.contains { $0 != nil }
    }

    /// Written as a chord chart does, lowest string first: "x32010".
    public var tab: String {
        frets.map { fret in
            guard let fret else { return "x" }
            return fret < 10 ? String(fret) : "(\(fret))"
        }.joined()
    }

    /// Where it sits on the neck, note by note.
    public var positions: [FretPosition] {
        frets.indices.compactMap { string in
            guard let fret = frets[string], let midi = notes[string] else { return nil }
            return FretPosition(string: string, fret: fret, midi: midi)
        }
    }
}

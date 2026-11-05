/// A chord name for display: the best reading, plus the runner-up when the same
/// notes have another common name.
public struct ChordName: Equatable, Sendable {
    public let name: String
    public let alternate: String?

    public init(name: String, alternate: String? = nil) {
        self.name = name
        self.alternate = alternate
    }
}

/// Names chords from MIDI notes.
///
/// A chord is a set of pitch classes, so every note is tried as the root and
/// the notes above it are matched against a table of chord shapes. Each reading
/// gets a cost, and the cheapest wins:
///  * The bass note decides ambiguous shapes. C E G A is C6 over C and Am7 over
///    A, because a root in the bass costs nothing and any other root costs a
///    little, which is what makes inversions read as slash chords.
///  * Leaving out the fifth is normal in a seventh chord, so it costs little.
///  * Otherwise the simpler chord wins, through the order of the table.
public enum ChordNamer {
    private static let noteNames = ["C", "D♭", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]

    /// Two-note names, by interval in semitones.
    private static let intervalNames = [
        1: "minor 2nd", 2: "major 2nd", 3: "minor 3rd", 4: "major 3rd", 5: "perfect 4th", 6: "tritone",
        7: "perfect 5th", 8: "minor 6th", 9: "major 6th", 10: "minor 7th", 11: "major 7th",
    ]

    private struct Shape {
        let suffix: String
        let intervals: Set<Int>
        /// Intervals a player may leave out without changing the chord's name.
        var optional: Set<Int> = []
    }

    /// Chord shapes, simplest first. Semitones above the root.
    private static let shapes: [Shape] = [
        Shape(suffix: "", intervals: [0, 4, 7]),
        Shape(suffix: "m", intervals: [0, 3, 7]),
        Shape(suffix: "dim", intervals: [0, 3, 6]),
        Shape(suffix: "aug", intervals: [0, 4, 8]),
        Shape(suffix: "sus4", intervals: [0, 5, 7]),
        Shape(suffix: "sus2", intervals: [0, 2, 7]),
        Shape(suffix: "7", intervals: [0, 4, 7, 10], optional: [7]),
        Shape(suffix: "m7", intervals: [0, 3, 7, 10], optional: [7]),
        Shape(suffix: "maj7", intervals: [0, 4, 7, 11], optional: [7]),
        Shape(suffix: "6", intervals: [0, 4, 7, 9], optional: [7]),
        Shape(suffix: "m6", intervals: [0, 3, 7, 9], optional: [7]),
        Shape(suffix: "dim7", intervals: [0, 3, 6, 9]),
        Shape(suffix: "m7♭5", intervals: [0, 3, 6, 10]),
        Shape(suffix: "m(maj7)", intervals: [0, 3, 7, 11], optional: [7]),
        Shape(suffix: "7sus4", intervals: [0, 5, 7, 10], optional: [7]),
        Shape(suffix: "add9", intervals: [0, 2, 4, 7]),
        Shape(suffix: "m(add9)", intervals: [0, 2, 3, 7]),
        Shape(suffix: "7♭5", intervals: [0, 4, 6, 10]),
        Shape(suffix: "7♯5", intervals: [0, 4, 8, 10]),
        Shape(suffix: "maj7♯5", intervals: [0, 4, 8, 11]),
        Shape(suffix: "9", intervals: [0, 2, 4, 7, 10], optional: [7]),
        Shape(suffix: "m9", intervals: [0, 2, 3, 7, 10], optional: [7]),
        Shape(suffix: "maj9", intervals: [0, 2, 4, 7, 11], optional: [7]),
        Shape(suffix: "6/9", intervals: [0, 2, 4, 7, 9], optional: [7]),
        Shape(suffix: "7♭9", intervals: [0, 1, 4, 7, 10], optional: [7]),
        Shape(suffix: "7♯9", intervals: [0, 3, 4, 7, 10], optional: [7]),
        Shape(suffix: "7♯11", intervals: [0, 4, 6, 7, 10], optional: [7]),
        Shape(suffix: "9sus4", intervals: [0, 2, 5, 7, 10], optional: [7]),
        Shape(suffix: "11", intervals: [0, 2, 4, 5, 7, 10], optional: [4, 7]),
        Shape(suffix: "m11", intervals: [0, 2, 3, 5, 7, 10], optional: [2, 7]),
        Shape(suffix: "13", intervals: [0, 2, 4, 7, 9, 10], optional: [2, 7]),
        Shape(suffix: "m13", intervals: [0, 2, 3, 7, 9, 10], optional: [2, 7]),
        Shape(suffix: "maj13", intervals: [0, 2, 4, 7, 9, 11], optional: [2, 7]),
        Shape(suffix: "9♯11", intervals: [0, 2, 4, 6, 7, 10], optional: [7]),
        Shape(suffix: "13♭9", intervals: [0, 1, 4, 7, 9, 10], optional: [7]),
    ]

    /// Costs, in order of how strongly they count against a reading.
    private static let missingNoteCost = 12
    private static let rootNotInBassCost = 8

    /// Name of the notes, or nil for fewer than two different pitch classes
    /// (one note, or octaves, is not a chord) or notes no shape fits.
    public static func name(of notes: [Int]) -> ChordName? {
        guard let bass = notes.min() else { return nil }
        let classes = Set(notes.map(pitchClass))
        switch classes.count {
        case 0, 1:
            return nil
        case 2:
            return interval(bass: pitchClass(bass), classes: classes)
        default:
            return chord(bass: pitchClass(bass), classes: classes)
        }
    }

    private static func pitchClass(_ note: Int) -> Int {
        ((note % 12) + 12) % 12
    }

    private static func interval(bass: Int, classes: Set<Int>) -> ChordName? {
        guard let other = classes.first(where: { $0 != bass }) else { return nil }
        let semitones = pitchClass(other - bass)
        // A bare fifth is a chord in its own right.
        if semitones == 7 { return ChordName(name: "\(noteNames[bass])5", alternate: "perfect 5th") }
        return ChordName(name: "\(noteNames[bass]) – \(noteNames[other])", alternate: intervalNames[semitones])
    }

    private static func chord(bass: Int, classes: Set<Int>) -> ChordName? {
        var readings: [(cost: Int, text: String)] = []
        for root in classes {
            let intervals = Set(classes.map { pitchClass($0 - root) })
            for (order, shape) in shapes.enumerated() {
                guard intervals.isSubset(of: shape.intervals) else { continue }
                let missing = shape.intervals.subtracting(intervals)
                guard missing.isSubset(of: shape.optional), intervals.count >= 3 else { continue }
                var cost = order + missing.count * missingNoteCost
                var text = noteNames[root] + shape.suffix
                if root != bass {
                    cost += rootNotInBassCost
                    text += "/\(noteNames[bass])"
                }
                readings.append((cost, text))
            }
        }
        let sorted = readings.sorted { ($0.cost, $0.text) < ($1.cost, $1.text) }
        guard let best = sorted.first else { return nil }
        return ChordName(name: best.text, alternate: sorted.dropFirst().first?.text)
    }
}

import ChordTheory
import Foundation

/// The kinds of chord the band's guitarist has grips for, in the order of the engine's
/// `ChordKind` (`engine/src/band/BandChart.h`), so the grip tables port line for line.
public enum ChordKind: Int, Sendable, CaseIterable {
    case major, minor, dom7, maj7, min7, maj6, min6, halfDim, dim7, sus4, dom7Sus4, aug, minMaj7
    case dom9, dom13, dom7b9, dom7s9, maj9, min9

    /// Semitones above the root, as the engine's `chordClasses` spells them.
    public var intervals: [Int] {
        switch self {
        case .major: [0, 4, 7]
        case .minor: [0, 3, 7]
        case .dom7: [0, 4, 7, 10]
        case .maj7: [0, 4, 7, 11]
        case .min7: [0, 3, 7, 10]
        case .maj6: [0, 4, 7, 9]
        case .min6: [0, 3, 7, 9]
        case .halfDim: [0, 3, 6, 10]
        case .dim7: [0, 3, 6, 9]
        case .sus4: [0, 5, 7]
        case .dom7Sus4: [0, 5, 7, 10]
        case .aug: [0, 4, 8]
        case .minMaj7: [0, 3, 7, 11]
        case .dom9: [0, 2, 4, 7, 10]
        case .dom13: [0, 2, 4, 7, 9, 10]
        case .dom7b9: [0, 1, 4, 7, 10]
        case .dom7s9: [0, 3, 4, 7, 10]
        case .maj9: [0, 2, 4, 7, 11]
        case .min9: [0, 2, 3, 7, 10]
        }
    }

    /// The suffix written after the root.
    public var suffix: String {
        switch self {
        case .major: ""
        case .minor: "m"
        case .dom7: "7"
        case .maj7: "maj7"
        case .min7: "m7"
        case .maj6: "6"
        case .min6: "m6"
        case .halfDim: "m7♭5"
        case .dim7: "dim7"
        case .sus4: "sus4"
        case .dom7Sus4: "7sus4"
        case .aug: "aug"
        case .minMaj7: "m(maj7)"
        case .dom9: "9"
        case .dom13: "13"
        case .dom7b9: "7♭9"
        case .dom7s9: "7♯9"
        case .maj9: "maj9"
        case .min9: "m9"
        }
    }

    /// The kind of chord in a set of pitch classes, given its root: the engine's `chordKindOf`.
    public static func of(classes: Set<Int>, root: Int) -> ChordKind {
        func has(_ interval: Int) -> Bool { classes.contains((root + interval) % 12) }
        if has(4) {
            if has(10) { return has(2) ? .dom9 : has(9) ? .dom13 : .dom7 }
            if has(11) { return has(2) ? .maj9 : .maj7 }
            if has(9) { return .maj6 }
            if has(8) && !has(7) { return .aug }
            return .major
        }
        if has(3) {
            if has(6) && has(9) && !has(7) { return .dim7 }
            if has(6) && has(10) { return .halfDim }
            if has(10) { return has(2) ? .min9 : .min7 }
            if has(11) { return .minMaj7 }
            if has(9) { return .min6 }
            return .minor
        }
        if has(5) { return has(10) ? .dom7Sus4 : .sus4 }
        if has(10) { return .dom7 }
        if has(11) { return .maj7 }
        return .major
    }
}

/// A chord to grip: its root, its bass (different in a slash chord) and its kind.
public struct GuitarChord: Sendable, Hashable {
    /// Pitch classes, 0 = C.
    public var root: Int
    public var bass: Int
    public var kind: ChordKind

    public init(root: Int, kind: ChordKind, bass: Int? = nil) {
        self.root = ((root % 12) + 12) % 12
        self.kind = kind
        self.bass = bass.map { (($0 % 12) + 12) % 12 } ?? self.root
    }

    /// Its notes as pitch classes, the bass included.
    public var classes: Set<Int> {
        Set(kind.intervals.map { (root + $0) % 12 }).union([bass])
    }

    /// The fifth, which a grip may leave out without changing the chord. None in a chord that
    /// alters it (diminished, half-diminished, augmented).
    public var optionalClasses: Set<Int> {
        kind.intervals.contains(7) ? [(root + 7) % 12] : []
    }

    /// Its name, as a chart writes it.
    public var name: String {
        Tuning.noteName(root) + kind.suffix + (bass == root ? "" : "/" + Tuning.noteName(bass))
    }

    /// Reads a chord symbol: a root (C, F♯, Bb…), a suffix the band reads ("m7", "maj7", "7♭9",
    /// "ø", "sus", …) or one `ChordNamer` writes, and an optional "/bass". Nil for anything else.
    public init?(symbol: String) {
        var text = Substring(symbol.trimmingCharacters(in: .whitespaces))
        var bass: Int?
        if let slash = text.lastIndex(of: "/") {
            var bassText = text[text.index(after: slash)...]
            guard let note = Self.readNote(&bassText), bassText.isEmpty else { return nil }
            bass = note
            text = text[..<slash]
        }
        guard let root = Self.readNote(&text) else { return nil }
        let suffix = text.replacingOccurrences(of: "♭", with: "b").replacingOccurrences(of: "♯", with: "#")
        guard let kind = Self.spellings[suffix] else { return nil }
        self.init(root: root, kind: kind, bass: bass)
    }

    /// The chord a player holds, from its MIDI notes: the root `ChordNamer` reads, the kind the
    /// band would read in those notes, and the lowest note as the bass. Nil for fewer than three
    /// different notes, which are an interval and not a chord.
    public init?(pitches: [Int]) {
        guard let lowest = pitches.min() else { return nil }
        let classes = Set(pitches.map { (($0 % 12) + 12) % 12 })
        guard classes.count >= 3, let named = ChordNamer.name(of: pitches)?.name else { return nil }
        var text = Substring(named)
        guard let root = Self.readNote(&text) else { return nil }
        self.init(root: root, kind: ChordKind.of(classes: classes, root: root), bass: lowest)
    }

    /// Reads a note name at the start of `text` and removes it.
    private static func readNote(_ text: inout Substring) -> Int? {
        let naturals: [Character: Int] = ["C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11]
        guard let letter = text.first, let natural = naturals[letter] else { return nil }
        text = text.dropFirst()
        var note = natural
        while let mark = text.first {
            if mark == "#" || mark == "♯" {
                note += 1
            } else if mark == "b" || mark == "♭" {
                note -= 1
            } else {
                break
            }
            text = text.dropFirst()
        }
        return (note + 12) % 12
    }

    /// The suffixes the band's charts read (`kSpellings` in `BandChart.cpp`), with ♭ and ♯ written
    /// b and #, and those `ChordNamer` writes that name the same chords.
    private static let spellings: [String: ChordKind] = [
        "": .major, "maj": .major, "M": .major, "add9": .major, "5": .major,
        "m": .minor, "min": .minor, "-": .minor, "m(add9)": .minor,
        "7": .dom7, "7b5": .dom7, "7#5": .dom7, "7#11": .dom7,
        "maj7": .maj7, "M7": .maj7, "Δ": .maj7, "Δ7": .maj7, "maj7#5": .maj7,
        "m7": .min7, "min7": .min7, "-7": .min7, "m11": .min7,
        "6": .maj6, "69": .maj6, "6/9": .maj6,
        "m6": .min6, "-6": .min6,
        "m7b5": .halfDim, "min7b5": .halfDim, "-7b5": .halfDim, "ø": .halfDim,
        "dim": .dim7, "dim7": .dim7, "o": .dim7, "o7": .dim7, "°": .dim7,
        "sus": .sus4, "sus4": .sus4,
        "7sus": .dom7Sus4, "7sus4": .dom7Sus4, "9sus4": .dom7Sus4,
        "+": .aug, "aug": .aug,
        "mM7": .minMaj7, "mmaj7": .minMaj7, "m(maj7)": .minMaj7,
        "9": .dom9, "11": .dom9, "9#11": .dom9,
        "13": .dom13, "13b9": .dom13,
        "7b9": .dom7b9,
        "7#9": .dom7s9, "7alt": .dom7s9,
        "maj9": .maj9, "maj13": .maj9,
        "m9": .min9, "m13": .min9,
    ]
}

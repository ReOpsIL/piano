import Foundation

/// Note names: "C4" is MIDI 60, middle C; "Bb3", "F#5", "C##4" and "E♭2" are read too.
public enum Pitch {
    static let naturals: [Character: Int] = ["C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11]
    static let accidentals: [Character: Int] = ["#": 1, "♯": 1, "b": -1, "♭": -1, "x": 2, "𝄪": 2, "n": 0, "♮": 0]
    private static let sharpNames = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
    private static let flatNames = ["C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"]

    /// General MIDI drum names a drum track may use instead of note names.
    public static let drumNames: [String: Int] = [
        "kick": 36, "bd": 36, "kick2": 35, "rim": 37, "sidestick": 37, "snare": 38, "sd": 38, "clap": 39,
        "snare2": 40, "tom3": 43, "floortom": 41, "lowtom": 43, "hat": 42, "hh": 42, "closedhat": 42,
        "pedalhat": 44, "tom2": 47, "midtom": 47, "openhat": 46, "oh": 46, "tom1": 50, "hightom": 50,
        "crash": 49, "ride": 51, "china": 52, "ridebell": 53, "bell": 53, "tamb": 54, "tambourine": 54,
        "splash": 55, "cowbell": 56, "crash2": 57, "shaker": 70, "maracas": 70, "clave": 75, "woodblock": 76,
    ]

    /// The MIDI note of a name like "C4", or nil.
    public static func midi(_ text: some StringProtocol) -> Int? {
        var rest = Substring(text)
        guard let letter = rest.first, let natural = naturals[Character(letter.uppercased())] else { return nil }
        rest = rest.dropFirst()
        var shift = 0
        while let next = rest.first, let step = accidentals[next], next != "n" || rest.count > 1 {
            // "b" is a flat only before the octave; a lone "b" after a letter is still a flat.
            shift += step
            rest = rest.dropFirst()
        }
        guard !rest.isEmpty, let octave = Int(rest), (-1...9).contains(octave) else { return nil }
        let midi = (octave + 1) * 12 + natural + shift
        return (0...127).contains(midi) ? midi : nil
    }

    /// "C4", spelled with flats or sharps.
    public static func name(_ midi: Int, flats: Bool = false) -> String {
        let octave = midi / 12 - 1
        return name(ofPitchClass: midi, flats: flats) + "\(octave)"
    }

    /// "Eb" or "D#".
    public static func name(ofPitchClass pc: Int, flats: Bool = false) -> String {
        (flats ? flatNames : sharpNames)[((pc % 12) + 12) % 12]
    }

    /// The pitch class of a name with no octave ("Bb", "F#"), or nil.
    public static func pitchClass(_ text: some StringProtocol) -> Int? {
        var rest = Substring(text)
        guard let letter = rest.first, let natural = naturals[Character(letter.uppercased())] else { return nil }
        rest = rest.dropFirst()
        var pc = natural
        while let next = rest.first, let step = accidentals[next] {
            pc += step
            rest = rest.dropFirst()
        }
        return rest.isEmpty ? ((pc % 12) + 12) % 12 : nil
    }
}

/// A chord symbol read into notes: "Cmaj7", "F#m7b5", "Bb7(#11)", "G/B", "Dsus4", "Eb6/9".
public struct ChordSymbol: Equatable, Sendable {
    public var root: Int
    /// Semitones above the root, the root (0) included, in order.
    public var intervals: [Int]
    /// A bass note other than the root ("/B"), as a pitch class.
    public var bass: Int?

    /// Suffixes, longest first so "maj7" wins over "maj" and "m7b5" over "m7".
    private static let qualities: [(String, [Int])] = [
        ("maj13", [0, 4, 7, 11, 14, 21]), ("maj9", [0, 4, 7, 11, 14]), ("maj7", [0, 4, 7, 11]),
        ("mmaj7", [0, 3, 7, 11]), ("m(maj7)", [0, 3, 7, 11]), ("minmaj7", [0, 3, 7, 11]),
        ("m7b5", [0, 3, 6, 10]), ("m7(b5)", [0, 3, 6, 10]), ("min7", [0, 3, 7, 10]),
        ("m13", [0, 3, 7, 10, 14, 21]), ("m11", [0, 3, 7, 10, 14, 17]), ("m9", [0, 3, 7, 10, 14]),
        ("m7", [0, 3, 7, 10]), ("m6/9", [0, 3, 7, 9, 14]), ("m69", [0, 3, 7, 9, 14]), ("m6", [0, 3, 7, 9]),
        ("madd9", [0, 3, 7, 14]), ("min", [0, 3, 7]), ("dim7", [0, 3, 6, 9]), ("dim", [0, 3, 6]),
        ("aug7", [0, 4, 8, 10]), ("aug", [0, 4, 8]), ("7sus4", [0, 5, 7, 10]), ("7sus", [0, 5, 7, 10]),
        ("9sus4", [0, 5, 7, 10, 14]), ("sus2", [0, 2, 7]), ("sus4", [0, 5, 7]), ("sus", [0, 5, 7]),
        ("add9", [0, 4, 7, 14]), ("add2", [0, 2, 4, 7]), ("6/9", [0, 4, 7, 9, 14]), ("69", [0, 4, 7, 9, 14]),
        ("13", [0, 4, 7, 10, 14, 21]), ("11", [0, 7, 10, 14, 17]), ("9", [0, 4, 7, 10, 14]),
        ("7alt", [0, 4, 10, 13, 15, 20]), ("alt", [0, 4, 10, 13, 15, 20]), ("7", [0, 4, 7, 10]),
        ("6", [0, 4, 7, 9]), ("5", [0, 7]), ("maj", [0, 4, 7]), ("m", [0, 3, 7]), ("+", [0, 4, 8]),
        ("", [0, 4, 7]),
    ]

    public init(root: Int, intervals: [Int], bass: Int? = nil) {
        self.root = ((root % 12) + 12) % 12
        self.intervals = Array(Set(intervals)).sorted()
        self.bass = bass
    }

    /// Reads a chord symbol, or nil if it is not one.
    public init?(_ text: String) {
        var symbol = text.trimmingCharacters(in: .whitespaces)
        for (from, to) in [("♭", "b"), ("♯", "#"), ("Δ", "maj7"), ("△", "maj7"), ("ø7", "m7b5"), ("ø", "m7b5"),
                           ("°7", "dim7"), ("o7", "dim7"), ("°", "dim"), ("-7", "m7"), ("-", "m"), ("M7", "maj7"),
                           ("ma7", "maj7"), ("Maj", "maj"), ("min7", "m7")] {
            symbol = symbol.replacingOccurrences(of: from, with: to)
        }
        guard let letter = symbol.first, let natural = Pitch.naturals[letter] else { return nil }
        var rest = Substring(symbol.dropFirst())
        var root = natural
        if let next = rest.first, next == "#" || next == "b" {
            root += next == "#" ? 1 : -1
            rest = rest.dropFirst()
        }
        var bass: Int?
        if let slash = rest.lastIndex(of: "/"), let pc = Pitch.pitchClass(rest[rest.index(after: slash)...]) {
            bass = pc
            rest = rest[..<slash]
        }
        var body = String(rest)
        // Alterations in brackets or after the quality: (b9), #11, b13, add9.
        var alterations: [Int] = []
        var removals: Set<Int> = []
        let lower = body.lowercased()
        guard let quality = Self.qualities.first(where: { lower.hasPrefix($0.0) }) else { return nil }
        body = String(body.dropFirst(quality.0.count))
        var intervals = quality.1
        var scanner = Substring(body.replacingOccurrences(of: "(", with: "").replacingOccurrences(of: ")", with: "")
            .replacingOccurrences(of: ",", with: ""))
        while !scanner.isEmpty {
            if scanner.hasPrefix("add") { scanner = scanner.dropFirst(3); continue }
            if scanner.hasPrefix("no") {
                scanner = scanner.dropFirst(2)
                let digits = scanner.prefix { $0.isNumber }
                if let degree = Int(digits) { removals.insert(Self.semitones(ofDegree: degree)) }
                scanner = scanner.dropFirst(digits.count)
                continue
            }
            var shift = 0
            if scanner.first == "b" { shift = -1; scanner = scanner.dropFirst() } else if scanner.first == "#" || scanner.first == "+" {
                shift = 1
                scanner = scanner.dropFirst()
            }
            let digits = scanner.prefix { $0.isNumber }
            guard let degree = Int(digits), [2, 4, 5, 6, 7, 9, 11, 13].contains(degree) else { return nil }
            scanner = scanner.dropFirst(digits.count)
            let base = Self.semitones(ofDegree: degree)
            if degree == 5 { removals.insert(7) }
            alterations.append(base + shift)
        }
        intervals = intervals.filter { !removals.contains($0) } + alterations
        self.init(root: root, intervals: intervals, bass: bass)
    }

    private static func semitones(ofDegree degree: Int) -> Int {
        switch degree {
        case 2: 2
        case 4: 5
        case 5: 7
        case 6: 9
        case 7: 10
        case 9: 14
        case 11: 17
        case 13: 21
        default: 0
        }
    }

    /// Pitch classes, root first.
    public var pitchClasses: [Int] { intervals.map { (root + $0) % 12 } }

    public var hasMinorThird: Bool { intervals.contains(3) && !intervals.contains(4) }
    /// The seventh: 10 or 11 semitones, 9 in a diminished seventh, or nil.
    public var seventh: Int? {
        if intervals.contains(11) { return 11 }
        if intervals.contains(10) { return 10 }
        if intervals.contains(9) && intervals.contains(6) && hasMinorThird { return 9 }
        return nil
    }
    /// The third, or the suspended note in its place.
    public var third: Int {
        if intervals.contains(4) { return 4 }
        if intervals.contains(3) { return 3 }
        if intervals.contains(5) { return 5 }
        return intervals.contains(2) ? 2 : 4
    }
    public var fifth: Int {
        for candidate in [7, 6, 8] where intervals.contains(candidate) { return candidate }
        return 7
    }
    /// The ninth as it is (13, 14 or 15), or the natural one.
    public var ninth: Int? { [14, 13, 15, 2].first { intervals.contains($0) }.map { $0 == 2 ? 14 : $0 } }
}

/// Chord charts written as text: "C | Am7 | F G7 | %". Bars are split by "|", the chords of a bar
/// share it equally, "%" repeats the bar before, and "C:3 G7:1" gives chords their beats.
public enum ChordChart {
    public struct Problem: Error, Equatable, Sendable {
        public let message: String
    }

    /// The changes of a chart, from `start` beats on.
    public static func parse(_ text: String, beatsPerBar: Double, start: Double = 0) throws -> [ChordChange] {
        var changes: [ChordChange] = []
        var previous: [(String, Double?)] = []
        var beat = start
        let bars = text.replacingOccurrences(of: "\n", with: "|").split(separator: "|", omittingEmptySubsequences: false)
        for (index, bar) in bars.enumerated() {
            let words = bar.split(whereSeparator: \.isWhitespace).map(String.init)
            if words.isEmpty {
                // Leading and trailing bar lines leave empty bars; a bar left empty inside the
                // chart carries the last chord on.
                if index == 0 || index == bars.count - 1 { continue }
                beat += beatsPerBar
                continue
            }
            var items: [(String, Double?)] = []
            if words == ["%"] {
                items = previous
            } else {
                for word in words {
                    let pieces = word.split(separator: ":")
                    let name = String(pieces[0])
                    let length = pieces.count > 1 ? Double(pieces[1]) : nil
                    if name == "/" || name == "." {
                        items.append((items.last?.0 ?? previous.last?.0 ?? "", length))
                        continue
                    }
                    guard ChordSymbol(name) != nil || name == "N.C." || name == "NC" else {
                        throw Problem(message: "\"\(name)\" in bar \(index + 1) is not a chord symbol.")
                    }
                    items.append((name, length))
                }
            }
            previous = items
            let given = items.compactMap(\.1).reduce(0, +)
            let open = items.filter { $0.1 == nil }.count
            let each = open > 0 ? max(beatsPerBar - given, 0) / Double(open) : 0
            var at = beat
            for (name, length) in items {
                if changes.last?.symbol != name { changes.append(ChordChange(beat: at, symbol: name)) }
                at += length ?? each
            }
            beat += max(beatsPerBar, at - beat)
        }
        return changes
    }

    /// Writes changes back as a chart, one bar a cell.
    public static func text(_ changes: [ChordChange], beatsPerBar: Double, bars: Int) -> String {
        guard !changes.isEmpty else { return "" }
        var cells: [String] = []
        for bar in 0..<max(bars, 1) {
            let start = Double(bar) * beatsPerBar
            let end = start + beatsPerBar
            var inBar = changes.filter { $0.beat >= start - 1e-6 && $0.beat < end - 1e-6 }
            if inBar.first.map({ $0.beat > start + 1e-6 }) ?? true,
               let carried = changes.last(where: { $0.beat < start + 1e-6 }) {
                inBar.insert(ChordChange(beat: start, symbol: carried.symbol), at: 0)
            }
            if inBar.isEmpty {
                cells.append("%")
                continue
            }
            let even = inBar.count > 1 && (0..<inBar.count).allSatisfy {
                abs(inBar[$0].beat - (start + Double($0) * beatsPerBar / Double(inBar.count))) < 1e-6
            }
            if inBar.count == 1 || even {
                cells.append(inBar.map(\.symbol).joined(separator: " "))
            } else {
                cells.append(inBar.enumerated().map { i, change in
                    let next = i + 1 < inBar.count ? inBar[i + 1].beat : end
                    return change.symbol + ":" + NoteText.beats(next - change.beat)
                }.joined(separator: " "))
            }
        }
        return cells.joined(separator: " | ")
    }
}

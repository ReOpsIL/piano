import Foundation

/// The text the assistant writes notes in, one voice a line.
///
///     C4:1 E4:0.5 G4:0.5 [C4 E4 G4]:2 | r:1 Bb3:1/3 C4:1/3 D4:1/3 F4:2~ | F4:1 r:3
///
/// - A note is a name and octave ("C4" is middle C), a chord is notes in brackets, a rest is "r".
/// - ":" gives the length in quarter-note beats: 1, 0.5, 1.5, or a fraction like 1/3 for triplets.
///   Without one, the length before is kept (1 at the start).
/// - "@" gives the velocity, 1–127 or pp, p, mp, mf, f, ff; it is kept until changed.
/// - "~" after a note ties it to the same note that follows, across a bar line.
/// - "|" is a bar line. Bars that do not add up are reported, so a mistake is found, not played.
/// - On a drum track, drum names (kick, snare, hat, openhat, ride, crash, tom1…) work as notes.
///
/// A track is one or more voices, each a line starting at the same beat: a held note under a
/// moving line needs two. The format is meant for models: plain, compact, and checked.
public enum NoteText {
    public struct Problem: Error, Equatable, Sendable, CustomStringConvertible {
        public let message: String
        public var description: String { message }
    }

    /// What reading a voice found.
    public struct Parsed: Sendable {
        public var notes: [Note] = []
        /// Bars whose length does not match the meter, as messages.
        public var warnings: [String] = []
        public var end: Double = 0
    }

    private static let dynamics: [String: Int] = ["ppp": 25, "pp": 40, "p": 55, "mp": 70, "mf": 85, "f": 100, "ff": 112, "fff": 124]

    /// Reads one voice from `start` beats on.
    public static func parse(_ text: String, start: Double = 0, beatsPerBar: Double, drums: Bool = false,
                             voice: Int = 1) throws -> Parsed {
        var parsed = Parsed()
        var beat = start
        var length = 1.0
        var velocity = 80
        var bar = 1
        var barStart = start
        /// Notes tied onward, by pitch: their index in `parsed.notes`.
        var tied: [Int: Int] = [:]

        var tokens: [String] = []
        // Brackets are kept together even with spaces inside.
        var current = ""
        var depth = 0
        for character in text {
            if character == "[" { depth += 1 }
            if character == "]" { depth = max(depth - 1, 0) }
            if (character.isWhitespace || character == ",") && depth == 0 {
                if !current.isEmpty { tokens.append(current) }
                current = ""
            } else if character == "|" && depth == 0 {
                if !current.isEmpty { tokens.append(current) }
                tokens.append("|")
                current = ""
            } else {
                current.append(character)
            }
        }
        if !current.isEmpty { tokens.append(current) }

        func fail(_ token: String, _ why: String) -> Problem {
            Problem(message: "Voice \(voice), bar \(bar), \"\(token)\": \(why)")
        }

        for token in tokens {
            if token == "|" || token == "||" || token == "|]" {
                let used = beat - barStart
                if abs(used - beatsPerBar) > 1e-3 {
                    // A short first bar is a pickup; anything else is reported.
                    if !(bar == 1 && used < beatsPerBar && used > 0) {
                        parsed.warnings.append("Voice \(voice), bar \(bar) has \(beats(used)) beats, not \(beats(beatsPerBar)).")
                    }
                }
                bar += 1
                barStart = beat
                continue
            }
            var body = Substring(token)
            var tie = false
            if body.hasSuffix("~") {
                tie = true
                body = body.dropLast()
            }
            if let at = body.lastIndex(of: "@") {
                let value = String(body[body.index(after: at)...]).lowercased()
                if let number = Int(value), (1...127).contains(number) {
                    velocity = number
                } else if let dynamic = dynamics[value] {
                    velocity = dynamic
                } else {
                    throw fail(token, "the velocity must be 1–127 or pp, p, mp, mf, f, ff.")
                }
                body = body[..<at]
            }
            if body.hasSuffix("~") {
                tie = true
                body = body.dropLast()
            }
            if let colon = body.lastIndex(of: ":") {
                let text = String(body[body.index(after: colon)...])
                guard let value = Self.length(text), value > 0, value <= 64 else {
                    throw fail(token, "\"\(text)\" is not a length in beats (1, 0.5, 1/3…).")
                }
                length = value
                body = body[..<colon]
            }
            if body.hasSuffix("~") {
                tie = true
                body = body.dropLast()
            }
            var pitches: [Int] = []
            if body == "r" || body == "R" || body == "rest" || body == "-" {
                pitches = []
            } else if body.hasPrefix("[") {
                guard body.hasSuffix("]") else { throw fail(token, "a chord needs a closing bracket.") }
                for name in body.dropFirst().dropLast().split(whereSeparator: { $0.isWhitespace || $0 == "," }) {
                    pitches.append(try pitch(String(name), drums: drums, token: token, fail: fail))
                }
                if pitches.isEmpty { throw fail(token, "an empty chord.") }
            } else {
                pitches = [try pitch(String(body), drums: drums, token: token, fail: fail)]
            }
            var stillTied: [Int: Int] = [:]
            for midi in pitches {
                if let index = tied[midi], abs(parsed.notes[index].end - beat) < 1e-6 {
                    parsed.notes[index].length += length
                    if tie { stillTied[midi] = index }
                } else {
                    parsed.notes.append(Note(beat: beat, length: length, midi: midi, velocity: velocity))
                    if tie { stillTied[midi] = parsed.notes.count - 1 }
                }
            }
            tied = stillTied
            beat += length
        }
        parsed.end = beat
        let used = beat - barStart
        if used > 1e-3, abs(used - beatsPerBar) > 1e-3, bar > 1, used > beatsPerBar {
            parsed.warnings.append("Voice \(voice), bar \(bar) has \(beats(used)) beats, not \(beats(beatsPerBar)).")
        }
        return parsed
    }

    private static func pitch(_ name: String, drums: Bool, token: String, fail: (String, String) -> Problem) throws -> Int {
        if let midi = Pitch.midi(name) { return midi }
        if let number = Int(name), (0...127).contains(number) { return number }
        if drums, let midi = Pitch.drumNames[name.lowercased()] { return midi }
        throw fail(token, "\"\(name)\" is not a note (write C4, F#3, Bb2\(drums ? ", or a drum name like kick, snare, hat" : "")).")
    }

    /// A length: "1", "0.5", "1/3", "3/2".
    static func length(_ text: String) -> Double? {
        let parts = text.split(separator: "/")
        if parts.count == 2, let a = Double(parts[0]), let b = Double(parts[1]), b > 0 { return a / b }
        return Double(text)
    }

    /// A number of beats as written: "1", "0.5", "1/3".
    public static func beats(_ value: Double) -> String {
        for denominator in [1, 2, 4, 8, 16] {
            let scaled = value * Double(denominator)
            if abs(scaled - scaled.rounded()) < 1e-4 {
                let text = String(format: "%.4f", value)
                    .replacingOccurrences(of: "0+$", with: "", options: .regularExpression)
                    .replacingOccurrences(of: "\\.$", with: "", options: .regularExpression)
                return text
            }
        }
        for denominator in [3, 6, 12, 24, 5, 10, 7, 9] {
            let scaled = value * Double(denominator)
            if abs(scaled - scaled.rounded()) < 1e-3 {
                let numerator = Int(scaled.rounded())
                let common = gcd(numerator, denominator)
                return "\(numerator / common)/\(denominator / common)"
            }
        }
        return String(format: "%.3f", value)
    }

    private static func gcd(_ a: Int, _ b: Int) -> Int { b == 0 ? max(abs(a), 1) : gcd(b, a % b) }

    // MARK: Writing

    /// A track's notes as voices of text, each a list of bars, so a range of bars can be cut out.
    /// Notes are placed on a grid of 1/48 beat, which keeps triplets and 32nds and hides the
    /// small timing differences of a played take.
    public static func voices(of track: Track, beatsPerBar: Double, key: Key, bars: Int) -> [[String]] {
        let grid = 1.0 / 48
        func snap(_ x: Double) -> Double { (x / grid).rounded() * grid }
        // Events: notes that start together and end together form a chord.
        struct Event {
            var beat: Double
            var length: Double
            var notes: [Note]
        }
        var groups: [String: Event] = [:]
        var order: [String] = []
        for note in track.notes {
            let beat = snap(note.beat)
            let length = max(snap(note.length), grid)
            let id = "\(beat)-\(length)"
            if groups[id] == nil {
                groups[id] = Event(beat: beat, length: length, notes: [])
                order.append(id)
            }
            groups[id]?.notes.append(note)
        }
        let events = order.compactMap { groups[$0] }.sorted { $0.beat != $1.beat ? $0.beat < $1.beat : $0.length > $1.length }
        // Voices: each event goes to the first voice that is free by then.
        var voices: [[Event]] = []
        var ends: [Double] = []
        for event in events {
            if let free = ends.firstIndex(where: { $0 <= event.beat + 1e-6 }) {
                voices[free].append(event)
                ends[free] = event.beat + event.length
            } else {
                voices.append([event])
                ends.append(event.beat + event.length)
            }
        }
        // A played legato note lets go a moment before the next: a gap that short is articulation,
        // not a rest, and writing it would double the text for nothing.
        for v in voices.indices where voices[v].count > 1 {
            for i in 0..<(voices[v].count - 1) {
                let gap = voices[v][i + 1].beat - (voices[v][i].beat + voices[v][i].length)
                if gap > 1e-6, gap <= 1.0 / 16 + 1e-6, voices[v][i].length >= 0.25 { voices[v][i].length += gap }
            }
        }
        let flats = key.prefersFlats
        let drumNames = Dictionary(Pitch.drumNames.filter { ["kick", "snare", "rim", "clap", "hat", "pedalhat", "openhat",
                                                              "tom1", "tom2", "tom3", "crash", "ride", "ridebell", "tamb",
                                                              "cowbell", "shaker", "floortom"].contains($0.key) }
                                    .map { ($0.value, $0.key) }, uniquingKeysWith: { a, _ in a })
        func name(_ midi: Int) -> String {
            if track.isDrums, let drum = drumNames[midi] { return drum }
            return Pitch.name(midi, flats: flats)
        }

        let barCount = max(bars, 1)
        return voices.map { events in
            var cells = [[String]](repeating: [], count: barCount)
            var lastLength = -1.0
            var lastVelocity = 80
            var lastBar = -1
            var position = 0.0
            func put(_ beat: Double, _ length: Double, _ pitches: [Int], velocity: Int?) {
                // Split at bar lines, tying what goes over.
                var at = beat
                var left = length
                while left > 1e-6 {
                    let bar = min(Int((at / beatsPerBar + 1e-6).rounded(.down)), barCount - 1)
                    let barEnd = bar == barCount - 1 ? Double.infinity : Double(bar + 1) * beatsPerBar
                    let piece = min(left, barEnd - at)
                    if bar != lastBar {
                        // Each bar states its length and loudness, so any range of bars reads alone.
                        lastBar = bar
                        lastLength = -1
                        lastVelocity = 80
                    }
                    var token: String
                    if pitches.isEmpty {
                        token = "r"
                    } else if pitches.count == 1 {
                        token = name(pitches[0])
                    } else {
                        token = "[" + pitches.map(name).joined(separator: " ") + "]"
                    }
                    if abs(piece - lastLength) > 1e-6 {
                        token += ":" + beats(piece)
                        lastLength = piece
                    }
                    if !pitches.isEmpty, left - piece > 1e-6 { token += "~" }
                    if let velocity, at == beat, abs(velocity - lastVelocity) > 6, !pitches.isEmpty {
                        token += "@\(velocity)"
                        lastVelocity = velocity
                    }
                    cells[bar].append(token)
                    at += piece
                    left -= piece
                }
            }
            for event in events {
                if event.beat > position + 1e-6 { put(position, event.beat - position, [], velocity: nil) }
                let pitches = Array(Set(event.notes.map(\.midi))).sorted()
                let velocity = event.notes.map(\.velocity).max() ?? 80
                put(event.beat, event.length, pitches, velocity: velocity)
                position = event.beat + event.length
            }
            // Bars after the voice's last note are rests, so every voice covers the same bars.
            let end = Double(barCount) * beatsPerBar
            if position < end - 1e-6 { put(position, end - position, [], velocity: nil) }
            return cells.map { $0.joined(separator: " ") }
        }
    }

    /// A track as text: its voices, each with the bars from `fromBar` to `toBar` (1-based, inclusive).
    public static func text(of track: Track, beatsPerBar: Double, key: Key, bars: Int,
                            fromBar: Int = 1, toBar: Int? = nil) -> [String] {
        let all = voices(of: track, beatsPerBar: beatsPerBar, key: key, bars: bars)
        let first = max(fromBar, 1) - 1
        let last = min(toBar ?? bars, bars) - 1
        guard first <= last else { return [] }
        return all.map { cells in
            cells[first...last].map { $0.isEmpty ? "r:\(beats(beatsPerBar))" : $0 }.joined(separator: " | ")
        }
    }
}

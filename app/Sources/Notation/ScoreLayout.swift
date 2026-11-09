/// A score laid out on one long grand staff, in staff spaces: x to the right, y down from the top.
///
/// It is drawn with a SMuFL music font (Bravura), whose em is four staff spaces, so a glyph's
/// origin goes exactly where the layout puts it. Everything is a list of simple shapes the view
/// draws as they come into sight: glyphs, lines, beams, ties and chord names.
public struct ScoreLayout: Sendable {
    /// SMuFL code points.
    public enum Glyph: UInt32, Sendable {
        case gClef = 0xE050, fClef = 0xE062
        case noteheadWhole = 0xE0A2, noteheadHalf = 0xE0A3, noteheadBlack = 0xE0A4
        case flat = 0xE260, natural = 0xE261, sharp = 0xE262, doubleSharp = 0xE263, doubleFlat = 0xE264
        case restWhole = 0xE4E3, restHalf = 0xE4E4, restQuarter = 0xE4E5, rest8th = 0xE4E6, rest16th = 0xE4E7
        case flag8thUp = 0xE240, flag8thDown = 0xE241, flag16thUp = 0xE242, flag16thDown = 0xE243
        case dot = 0xE1E7
        case tuplet3 = 0xE883
        case timeSig0 = 0xE080

        static func accidental(_ alter: Int) -> Glyph {
            switch alter {
            case ..<(-1): .doubleFlat
            case -1: .flat
            case 1: .sharp
            case 2...: .doubleSharp
            default: .natural
            }
        }
    }

    public struct PlacedGlyph: Sendable {
        public var code: UInt32
        public var x: Double, y: Double
    }

    public struct Line: Sendable {
        public var x1: Double, y1: Double, x2: Double, y2: Double
        public var thickness: Double
    }

    /// A beam: a slanted band from (x1, y1) to (x2, y2), its edge on that line and `thickness`
    /// towards the notes when `down` is false (stems up) or away from them otherwise.
    public struct Beam: Sendable {
        public var x1: Double, y1: Double, x2: Double, y2: Double
        public var thickness: Double
    }

    public struct Tie: Sendable {
        public var x1: Double, x2: Double, y: Double
        /// Curves up (over the notes) rather than down.
        public var up: Bool
    }

    public struct Label: Sendable {
        public var text: String
        public var x: Double, y: Double
    }

    public var glyphs: [PlacedGlyph] = []
    public var lines: [Line] = []
    public var beams: [Beam] = []
    public var ties: [Tie] = []
    public var labels: [Label] = []
    /// What stays at the left as the music goes by: clefs and key signature, and the line joining the staves.
    public var header: [PlacedGlyph] = []
    public var headerLines: [Line] = []
    public var headerWidth = 0.0
    public var width = 0.0
    public let height: Double
    /// The top line of each staff.
    public let staffTops: [Double]
    /// Where each moment of the score is: units, and the x of its notes.
    public var columns: [(units: Int, x: Double)] = []

    /// The x of a moment of the score, between its columns.
    public func x(atUnits units: Double) -> Double {
        guard let first = columns.first else { return headerWidth }
        if units <= Double(first.units) { return first.x }
        var low = 0, high = columns.count - 1
        while high - low > 1 {
            let mid = (low + high) / 2
            if Double(columns[mid].units) <= units { low = mid } else { high = mid }
        }
        let a = columns[low], b = columns[high]
        guard b.units > a.units else { return a.x }
        let t = min(max((units - Double(a.units)) / Double(b.units - a.units), 0), 1)
        return a.x + t * (b.x - a.x)
    }

    /// The moment of the score at `x`: the inverse of `x(atUnits:)`.
    public func units(atX x: Double) -> Double {
        guard let first = columns.first, let last = columns.last else { return 0 }
        if x <= first.x { return Double(first.units) }
        if x >= last.x { return Double(last.units) }
        var low = 0, high = columns.count - 1
        while high - low > 1 {
            let mid = (low + high) / 2
            if columns[mid].x <= x { low = mid } else { high = mid }
        }
        let a = columns[low], b = columns[high]
        guard b.x > a.x else { return Double(a.units) }
        return Double(a.units) + (x - a.x) / (b.x - a.x) * Double(b.units - a.units)
    }

    // MARK: Building

    static let noteWidth = 1.18
    static let stemThickness = 0.12
    static let stemLength = 3.5
    static let beamThickness = 0.5
    static let beamGap = 0.25
    static let lineThickness = 0.13
    static let ledgerExtension = 0.4

    public init(score: Score) {
        // Room above the treble staff for its high notes and the chord names, below the bass for low ones.
        let positions = score.staves.map { staff in
            staff.voices.flatMap { $0.flatMap { $0.notes.map { staff.position(ofStep: $0.step) } } }
        }
        // Stems reach three and a half spaces past their notes, and the chord names go above them.
        let above = min(max(Double((positions[0].max() ?? 8) - 8) / 2 + 3.2, 1.5), 7)
        let below = max(0, Double(-(positions[1].min() ?? 0)) / 2 + 2)
        let trebleTop = 2.6 + above
        let bassTop = trebleTop + 4 + 6.5
        staffTops = [trebleTop, bassTop]
        height = bassTop + 4 + min(below, 6) + 1
        let chordRow = 1.6

        var builder = Builder(score: score, staffTops: staffTops)
        builder.header()
        headerWidth = builder.headerWidth
        header = builder.headerGlyphs
        headerLines = builder.headerLines
        builder.music(chordRow: chordRow)
        glyphs = builder.glyphs
        lines = builder.lines
        beams = builder.beams
        ties = builder.ties
        labels = builder.labels
        columns = builder.columns
        width = builder.width
    }
}

// MARK: - The builder

private struct Builder {
    typealias L = ScoreLayout
    let score: Score
    let staffTops: [Double]

    var glyphs: [L.PlacedGlyph] = []
    var lines: [L.Line] = []
    var beams: [L.Beam] = []
    var ties: [L.Tie] = []
    var labels: [L.Label] = []
    var headerGlyphs: [L.PlacedGlyph] = []
    var headerLines: [L.Line] = []
    var headerWidth = 0.0
    var columns: [(units: Int, x: Double)] = []
    var width = 0.0

    init(score: Score, staffTops: [Double]) {
        self.score = score
        self.staffTops = staffTops
    }

    func y(_ position: Int, staff: Int) -> Double { staffTops[staff] + Double(8 - position) / 2 }

    mutating func header() {
        headerGlyphs.append(.init(code: L.Glyph.gClef.rawValue, x: 0.8, y: y(2, staff: 0)))
        headerGlyphs.append(.init(code: L.Glyph.fClef.rawValue, x: 0.8, y: y(6, staff: 1)))
        // Key signature: the usual places, the bass a third lower in staff positions.
        let sharps = [8, 5, 9, 6, 3, 7, 4], flats = [4, 7, 3, 6, 2, 5, 1]
        let count = min(abs(score.fifths), 7)
        var x = 3.8
        for i in 0..<count {
            let position = score.fifths > 0 ? sharps[i] : flats[i]
            let glyph = score.fifths > 0 ? L.Glyph.sharp : L.Glyph.flat
            headerGlyphs.append(.init(code: glyph.rawValue, x: x, y: y(position, staff: 0)))
            headerGlyphs.append(.init(code: glyph.rawValue, x: x, y: y(position - 2, staff: 1)))
            x += score.fifths > 0 ? 1.0 : 0.9
        }
        headerWidth = x + 0.8
        // The line joining the staves at the left.
        headerLines.append(.init(x1: 0.1, y1: staffTops[0], x2: 0.1, y2: staffTops[1] + 4, thickness: 0.18))
    }

    // MARK: Columns

    /// Every moment something starts, with room for it in proportion to how long until the next.
    mutating func placeColumns() -> [Int: Double] {
        var starts = Set<Int>()
        for staff in score.staves {
            for voice in staff.voices {
                for event in voice where !event.wholeBar { starts.insert(event.start) }
            }
        }
        for bar in 0...score.bars { starts.insert(bar * score.barUnits) }
        let sorted = starts.sorted()
        // Room for accidentals before a column.
        var needsAccidental = Set<Int>()
        for staff in score.staves {
            for voice in staff.voices {
                for event in voice where event.notes.contains(where: { $0.accidental != nil }) { needsAccidental.insert(event.start) }
            }
        }
        var x = headerWidth + 1.0
        // The time signature, at the start.
        glyphTime(at: x)
        x += 3.0
        var placed: [Int: Double] = [:]
        // Each chord name needs room before the next: about 1.35 spaces a character.
        let names = Dictionary(score.chords.map { ($0.start, Double($0.name.count) * 1.35 + 0.6) }, uniquingKeysWith: max)
        var nameEnd = -Double.infinity
        for (i, units) in sorted.enumerated() {
            let isBar = units % score.barUnits == 0
            if isBar && units > 0 { x += 1.2 }  // after the bar line
            if needsAccidental.contains(units) { x += 1.1 }
            if let width = names[units] {
                x = max(x, nameEnd)
                nameEnd = x + width
            }
            placed[units] = x
            columns.append((units, x))
            guard i + 1 < sorted.count else { break }
            let gap = Double(sorted[i + 1] - units) / 3
            x += 1.3 + 1.9 * gap.squareRoot()
            if (sorted[i + 1]) % score.barUnits == 0 { x += 0.2 }
        }
        width = x + 2
        return placed
    }

    mutating func glyphTime(at x: Double) {
        for (staff, _) in staffTops.enumerated() {
            digits(score.numerator, x: x, y: y(6, staff: staff))
            digits(score.denominator, x: x, y: y(2, staff: staff))
        }
    }

    mutating func digits(_ value: Int, x: Double, y: Double) {
        let text = String(value)
        var dx = text.count > 1 ? -0.4 : 0
        for character in text {
            guard let digit = character.wholeNumberValue else { continue }
            glyphs.append(.init(code: L.Glyph.timeSig0.rawValue + UInt32(digit), x: x + dx, y: y))
            dx += 1.8
        }
    }

    // MARK: Music

    mutating func music(chordRow: Double) {
        let at = placeColumns()
        let barUnits = score.barUnits
        let barX = { (bar: Int) -> Double in (at[bar * barUnits] ?? 0) - 1.2 }

        // Staff lines, and bar lines through both staves.
        for staff in 0..<2 {
            for line in 0..<5 {
                let yy = staffTops[staff] + Double(line)
                lines.append(.init(x1: 0, y1: yy, x2: width, y2: yy, thickness: L.lineThickness))
            }
        }
        for bar in 1...score.bars {
            let x = bar == score.bars ? (at[bar * score.barUnits] ?? width) : barX(bar)
            let thick = bar == score.bars
            lines.append(.init(x1: x, y1: staffTops[0], x2: x, y2: staffTops[1] + 4, thickness: 0.16))
            if thick {
                lines.append(.init(x1: x + 0.5, y1: staffTops[0], x2: x + 0.5, y2: staffTops[1] + 4, thickness: 0.5))
                width = x + 1.5
            }
        }

        for chord in score.chords {
            labels.append(.init(text: chord.name, x: at[chord.start] ?? xAt(Double(chord.start)), y: chordRow))
        }

        for (s, staff) in score.staves.enumerated() {
            let twoVoices = staff.voices.count > 1
            for (v, voice) in staff.voices.enumerated() {
                // Bars where the second voice plays: only there are its rests shown.
                var playing = Set<Int>()
                if v > 0 { for event in voice where !event.isRest { playing.insert(event.start / score.barUnits) } }
                var heads: [Int: [Double]] = [:]  // event index -> y of each note, for ties
                var drawn: [(index: Int, x: Double)] = []
                for (i, event) in voice.enumerated() {
                    if event.isRest {
                        if v > 0 && !playing.contains(event.start / score.barUnits) { continue }
                        // With two voices, a rest sits where its own voice's notes are.
                        var near: Int?
                        if twoVoices {
                            let neighbour = voice[i...].first { !$0.isRest } ?? voice[..<i].last { !$0.isRest }
                            near = neighbour.map { event in
                                let positions = event.notes.map { staff.position(ofStep: $0.step) }
                                return v == 0 ? (positions.max() ?? 6) : (positions.min() ?? 2)
                            }
                        }
                        rest(event, x: event.wholeBar ? (barX(event.start / score.barUnits) + barX(event.start / score.barUnits + 1)) / 2 - 0.7
                                                       : at[event.start] ?? 0,
                             staff: s, voice: twoVoices ? v + 1 : 0, near: near)
                        continue
                    }
                    let x = at[event.start] ?? 0
                    heads[i] = noteheads(event, x: x, staff: staff, s: s)
                    drawn.append((i, x))
                }
                stemsAndBeams(voice, drawn: drawn, staff: staff, s: s, voiceNumber: twoVoices ? v + 1 : 0)
                // Ties, to the next event of the voice.
                for (i, event) in voice.enumerated() where !event.isRest {
                    guard i + 1 < voice.count, let x1 = at[event.start], let x2 = at[voice[i + 1].start] else { continue }
                    let up = twoVoices ? v == 0 : stemUp(event.notes, staff: staff) == false
                    for note in event.notes where note.tiedToNext {
                        let yy = y(staff.position(ofStep: note.step), staff: s)
                        ties.append(.init(x1: x1 + L.noteWidth + 0.15, x2: x2 - 0.15, y: yy + (up ? -0.55 : 0.55), up: up))
                    }
                }
            }
        }
    }

    func xAt(_ units: Double) -> Double {
        var last = columns.first?.x ?? 0
        for column in columns {
            if Double(column.units) > units { return last }
            last = column.x
        }
        return last
    }

    mutating func rest(_ event: ScoreEvent, x: Double, staff: Int, voice: Int, near: Int? = nil) {
        // Voices move their rests out of each other's way: the upper at least a space up, the lower
        // two down, and each towards its own notes. Even shifts keep a rest on its usual lines.
        var shift = voice == 1 ? 2 : voice == 2 ? -4 : 0
        if let near {
            // Clear of its own voice's notes, on the far side from the other voice.
            let toward = ((near + (voice == 1 ? 3 : -3)) - 4) / 2 * 2
            shift = voice == 1 ? max(shift, min(toward, 12)) : min(shift, max(toward, -12))
        }
        let glyph: L.Glyph
        var position = 4 + shift
        if event.wholeBar || event.value == .whole {
            glyph = .restWhole
            position = 6 + shift
        } else {
            switch event.value {
            case .half: glyph = .restHalf
            case .quarter: glyph = .restQuarter
            case .eighth: glyph = .rest8th
            default: glyph = .rest16th
            }
        }
        glyphs.append(.init(code: glyph.rawValue, x: x, y: y(position, staff: staff)))
        if event.dots > 0 { glyphs.append(.init(code: L.Glyph.dot.rawValue, x: x + 1.6, y: y(5 + shift, staff: staff))) }
    }

    func stemUp(_ notes: [ScoreNote], staff: ScoreStaff) -> Bool {
        let positions = notes.map { staff.position(ofStep: $0.step) }
        guard let low = positions.min(), let high = positions.max() else { return true }
        // The note farthest from the middle line decides; on the middle line, down.
        return 4 - low > high - 4
    }

    /// Draws a chord's heads, ledger lines, accidentals and dots; returns the y of each head.
    mutating func noteheads(_ event: ScoreEvent, x: Double, staff: ScoreStaff, s: Int) -> [Double] {
        let head: L.Glyph = event.value == .whole ? .noteheadWhole : event.value == .half ? .noteheadHalf : .noteheadBlack
        let positions = event.notes.map { staff.position(ofStep: $0.step) }
        // Seconds: the upper of each pair beside the stem.
        var offsets = [Double](repeating: 0, count: positions.count)
        for i in 1..<max(positions.count, 1) where positions[i] - positions[i - 1] == 1 && offsets[i - 1] == 0 {
            offsets[i] = L.noteWidth
        }
        var accidentalColumn = 0
        var lastAccidental: Int?
        for (i, note) in event.notes.enumerated().reversed() {
            let position = positions[i]
            let yy = y(position, staff: s)
            glyphs.append(.init(code: head.rawValue, x: x + offsets[i], y: yy))
            if let accidental = note.accidental {
                // Accidentals closer than a sixth step left, out of each other's way.
                if let last = lastAccidental, last - position < 6 { accidentalColumn += 1 } else { accidentalColumn = 0 }
                lastAccidental = position
                glyphs.append(.init(code: L.Glyph.accidental(accidental).rawValue,
                                    x: x - 1.1 - Double(accidentalColumn) * 0.9, y: yy))
            }
            if event.dots > 0 {
                let dotPosition = position % 2 == 0 ? position + 1 : position
                glyphs.append(.init(code: L.Glyph.dot.rawValue, x: x + L.noteWidth + 0.35 + (offsets.max() ?? 0),
                                    y: y(dotPosition, staff: s)))
            }
        }
        // Ledger lines.
        if let low = positions.min(), low < -1 {
            for p in stride(from: -2, through: low, by: -2) { ledger(x: x, y: y(p, staff: s), wide: offsets.max() ?? 0) }
        }
        if let high = positions.max(), high > 9 {
            for p in stride(from: 10, through: high, by: 2) { ledger(x: x, y: y(p, staff: s), wide: offsets.max() ?? 0) }
        }
        return positions.map { y($0, staff: s) }
    }

    mutating func ledger(x: Double, y: Double, wide: Double) {
        lines.append(.init(x1: x - L.ledgerExtension, y1: y, x2: x + L.noteWidth + wide + L.ledgerExtension, y2: y,
                           thickness: 0.16))
    }

    // MARK: Stems and beams

    mutating func stemsAndBeams(_ voice: [ScoreEvent], drawn: [(index: Int, x: Double)], staff: ScoreStaff, s: Int,
                                voiceNumber: Int) {
        // Beam groups: eighths and shorter, within a beat, unbroken by rests.
        var groups: [[(index: Int, x: Double)]] = []
        var current: [(index: Int, x: Double)] = []
        var lastEnd = -1
        func close() {
            if !current.isEmpty { groups.append(current) }
            current = []
        }
        for item in drawn {
            let event = voice[item.index]
            let beamed = event.value.beams > 0
            let beat = event.start % score.barUnits / score.beatUnits
            if !beamed {
                close()
                groups.append([item])
                lastEnd = -1
                continue
            }
            if let first = current.first {
                let firstEvent = voice[first.index]
                let sameBeat = firstEvent.start / score.barUnits == event.start / score.barUnits
                    && firstEvent.start % score.barUnits / score.beatUnits == beat
                if !sameBeat || lastEnd != event.start { close() }
            }
            current.append(item)
            lastEnd = event.end
        }
        close()

        for group in groups {
            let events = group.map { voice[$0.index] }
            let up: Bool
            if voiceNumber == 1 { up = true } else if voiceNumber == 2 { up = false } else {
                up = stemUp(events.flatMap(\.notes), staff: staff)
            }
            // In y, which grows downward: the lowest note's y is the largest.
            let lows = events.map { y(staff.position(ofStep: $0.notes.first?.step ?? 0), staff: s) }
            let highs = events.map { y(staff.position(ofStep: $0.notes.last?.step ?? 0), staff: s) }
            let stemX = group.map { $0.x + (up ? L.noteWidth - L.stemThickness / 2 : L.stemThickness / 2) }

            if group.count == 1 {
                let event = events[0]
                guard event.value != .whole else { continue }
                let from = up ? lows[0] : highs[0]
                var end = up ? highs[0] - L.stemLength : lows[0] + L.stemLength
                // Stems reach the middle line from far ledger notes.
                let middle = staffTops[s] + 2
                if up && end > middle && highs[0] > staffTops[s] + 4 { end = middle }
                if !up && end < middle && lows[0] < staffTops[s] { end = middle }
                lines.append(.init(x1: stemX[0], y1: from, x2: stemX[0], y2: end, thickness: L.stemThickness))
                if event.value.beams > 0 {
                    let flag: L.Glyph = event.value == .sixteenth ? (up ? .flag16thUp : .flag16thDown) : (up ? .flag8thUp : .flag8thDown)
                    glyphs.append(.init(code: flag.rawValue, x: stemX[0] - L.stemThickness / 2, y: end))
                }
                if event.triplet { tupletNumber(x: group[0].x + 0.6, y: up ? end - 1.0 : end + 1.8) }
                continue
            }

            // A beam from the first stem to the last, sloped a little with the music.
            let x1 = stemX.first!, x2 = stemX.last!
            let ends = up ? highs.map { $0 - L.stemLength } : lows.map { $0 + L.stemLength }
            var slope = (ends.last! - ends.first!) / max(x2 - x1, 1)
            slope = min(max(slope, -0.12), 0.12)
            var offset = ends.first!
            // Every stem at least 2.8 long, and reaching past the notes.
            for (i, x) in stemX.enumerated() {
                let beamY = offset + slope * (x - x1)
                if up {
                    let limit = highs[i] - 2.8
                    if beamY > limit { offset -= beamY - limit }
                } else {
                    let limit = lows[i] + 2.8
                    if beamY < limit { offset += limit - beamY }
                }
            }
            let beamAt = { (x: Double) in offset + slope * (x - x1) }
            for (i, x) in stemX.enumerated() {
                lines.append(.init(x1: x, y1: up ? lows[i] : highs[i], x2: x, y2: beamAt(x), thickness: L.stemThickness))
            }
            let toward = up ? 1.0 : -1.0  // from the beam's edge toward the notes
            beams.append(.init(x1: x1 - L.stemThickness / 2, y1: beamAt(x1), x2: x2 + L.stemThickness / 2, y2: beamAt(x2),
                               thickness: L.beamThickness * toward))
            // Sixteenths: a second beam between neighbours that both have one, a stub for one alone.
            let second = (L.beamThickness + L.beamGap) * toward
            for (i, event) in events.enumerated() where event.value.beams >= 2 {
                let left = i > 0 && events[i - 1].value.beams >= 2
                let right = i + 1 < events.count && events[i + 1].value.beams >= 2
                if right {
                    beams.append(.init(x1: stemX[i], y1: beamAt(stemX[i]) + second, x2: stemX[i + 1],
                                       y2: beamAt(stemX[i + 1]) + second, thickness: L.beamThickness * toward))
                } else if !left {
                    let towardNeighbour = i == 0 ? 1.0 : -1.0
                    let xEnd = stemX[i] + towardNeighbour * 1.1
                    beams.append(.init(x1: min(stemX[i], xEnd), y1: beamAt(min(stemX[i], xEnd)) + second,
                                       x2: max(stemX[i], xEnd), y2: beamAt(max(stemX[i], xEnd)) + second,
                                       thickness: L.beamThickness * toward))
                }
            }
            if events.contains(where: \.triplet) {
                let mid = (x1 + x2) / 2
                tupletNumber(x: mid - 0.5, y: up ? beamAt(mid) - 0.9 : beamAt(mid) + 1.7)
            }
        }
    }

    mutating func tupletNumber(x: Double, y: Double) {
        glyphs.append(.init(code: L.Glyph.tuplet3.rawValue, x: x, y: y))
    }
}

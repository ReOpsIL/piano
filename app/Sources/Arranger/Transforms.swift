import ChordTheory
import Foundation

/// Changes to an arrangement, made by code so they are exact: the model chooses what to do, and
/// none of it depends on the model writing every note again.
///
/// Each takes the tracks to work on (all when `tracks` is nil) and reports what it did.
public extension Arrangement {
    struct Problem: Error, Equatable, Sendable, CustomStringConvertible {
        public let message: String
        public init(_ message: String) { self.message = message }
        public var description: String { message }
    }

    /// The tracks a change applies to: those named, or all.
    func indices(_ names: [String]?) throws -> [Int] {
        guard let names, !names.isEmpty else { return Array(tracks.indices) }
        return try names.map { name in
            guard let index = trackIndex(named: name) else {
                throw Problem("There is no track called \"\(name)\"; the tracks are " +
                              tracks.map { "\"\($0.name)\"" }.joined(separator: ", ") + ".")
            }
            return index
        }
    }

    // MARK: Pitch

    /// Moves notes by semitones. Done to every track, the key and chord symbols move too.
    mutating func transpose(_ semitones: Int, tracks names: [String]? = nil) throws {
        let chosen = try indices(names)
        for i in chosen where !tracks[i].isDrums {
            tracks[i].notes = tracks[i].notes.map { var n = $0; n.midi = min(max(n.midi + semitones, 0), 127); return n }
        }
        if chosen.count == tracks.count {
            let flats = Key(tonic: key.tonic + semitones, mode: key.mode).prefersFlats
            key = Key(tonic: key.tonic + semitones, mode: key.mode)
            chords = chords.map { ChordChange(beat: $0.beat, symbol: Self.transposeSymbol($0.symbol, by: semitones, flats: flats)) }
        }
    }

    /// Moves tracks by whole octaves.
    mutating func octave(_ octaves: Int, tracks names: [String]?) throws {
        for i in try indices(names) where !tracks[i].isDrums {
            tracks[i].notes = tracks[i].notes.map { var n = $0; n.midi = min(max(n.midi + 12 * octaves, 0), 127); return n }
        }
    }

    /// Changes the key. In the same mode, everything moves to the new tonic, by the shorter way.
    /// To another mode (major to minor, say), each note of the old scale goes to the same degree of
    /// the new one, and notes outside it keep their distance from the degree below; chord symbols
    /// are worked out again from their mapped notes.
    mutating func changeKey(to target: Key) throws {
        var shift = (target.tonic - key.tonic + 12) % 12
        if shift > 6 { shift -= 12 }
        if target.mode == key.mode {
            try transpose(shift)
            key = target
            return
        }
        let from = key
        func map(_ midi: Int) -> Int {
            let pc = ((midi - from.tonic) % 12 + 12) % 12
            // The degree at or below, and how far above it the note is.
            let steps = from.mode.steps
            let degree = steps.lastIndex { $0 <= pc } ?? 0
            let offset = pc - steps[degree]
            let newPc = target.mode.steps[degree] + offset
            return midi - pc + newPc + shift
        }
        for i in tracks.indices where !tracks[i].isDrums {
            tracks[i].notes = tracks[i].notes.map { var n = $0; n.midi = min(max(map(n.midi), 0), 127); return n }
        }
        chords = chords.map { change in
            guard let chord = ChordSymbol(change.symbol) else { return change }
            let notes = chord.intervals.map { map(48 + chord.root + $0) }
            let bass = chord.bass.map { map(36 + $0) }
            let named = ChordNamer.name(of: (bass.map { [$0] } ?? []) + notes)?.name ?? change.symbol
            return ChordChange(beat: change.beat, symbol: Self.plainSymbol(named, flats: target.prefersFlats))
        }
        key = target
    }

    static func transposeSymbol(_ symbol: String, by semitones: Int, flats: Bool) -> String {
        guard let chord = ChordSymbol(symbol) else { return symbol }
        var rest = symbol.trimmingCharacters(in: .whitespaces).dropFirst()
        if let first = rest.first, first == "#" || first == "b" || first == "♯" || first == "♭" { rest = rest.dropFirst() }
        var suffix = String(rest)
        if let slash = suffix.lastIndex(of: "/"), let bass = chord.bass {
            suffix = String(suffix[..<slash]) + "/" + Pitch.name(ofPitchClass: bass + semitones, flats: flats)
        }
        return Pitch.name(ofPitchClass: chord.root + semitones, flats: flats) + suffix
    }

    /// ChordNamer writes ♭ and ♯ and may add words; symbols here are plain.
    static func plainSymbol(_ name: String, flats: Bool) -> String {
        var text = name.replacingOccurrences(of: "♭", with: "b").replacingOccurrences(of: "♯", with: "#")
        if let space = text.firstIndex(of: " ") { text = String(text[..<space]) }
        guard let chord = ChordSymbol(text) else { return text }
        let rootLength = text.count > 1 && (text.dropFirst().first == "b" || text.dropFirst().first == "#") ? 2 : 1
        return Pitch.name(ofPitchClass: chord.root, flats: flats) + text.dropFirst(rootLength)
    }

    // MARK: Time

    mutating func setTempo(_ bpm: Double) {
        tempo = min(max(bpm, 20), 400)
    }

    /// Stretches time: 2 is half time (twice as long), 0.5 double time. The tempo stays.
    mutating func stretch(_ factor: Double) throws {
        guard factor >= 0.125, factor <= 8 else { throw Problem("The stretch factor must be between 0.125 and 8.") }
        for i in tracks.indices {
            tracks[i].notes = tracks[i].notes.map { var n = $0; n.beat *= factor; n.length *= factor; return n }
            tracks[i].sustain = tracks[i].sustain.map { PedalSpan(start: $0.start * factor, end: $0.end * factor) }
        }
        chords = chords.map { ChordChange(beat: $0.beat * factor, symbol: $0.symbol) }
    }

    /// Changes the meter, keeping every note where it is in time (bar lines move).
    mutating func setMeter(_ meter: Meter) {
        self.meter = meter
    }

    /// Swings (or straightens) the off-beats: with `ratio` 0.67 the first of each pair of eighths
    /// takes two thirds of the beat. `from` is the ratio it was played with (0.5 if straight), so
    /// swing can be taken out again with `ratio` 0.5. `unit` is the length of the swung note: 0.5
    /// for eighths, 0.25 for sixteenths.
    mutating func swing(ratio: Double, from: Double = 0.5, unit: Double = 0.5, tracks names: [String]? = nil) throws {
        guard (0.5...0.8).contains(ratio), (0.5...0.8).contains(from) else { throw Problem("Swing ratios go from 0.5 (straight) to 0.8.") }
        guard unit == 0.5 || unit == 0.25 else { throw Problem("Swing eighths (0.5) or sixteenths (0.25).") }
        let pair = unit * 2
        func warp(_ t: Double) -> Double {
            let base = (t / pair).rounded(.down) * pair
            let x = (t - base) / pair
            // Undo the old swing to straight time, then apply the new.
            let straight = x <= from ? x / from * 0.5 : 0.5 + (x - from) / (1 - from) * 0.5
            let swung = straight <= 0.5 ? straight / 0.5 * ratio : ratio + (straight - 0.5) / 0.5 * (1 - ratio)
            return base + swung * pair
        }
        for i in try indices(names) {
            tracks[i].notes = tracks[i].notes.map { note in
                var n = note
                let start = warp(note.beat)
                let end = warp(note.end)
                n.beat = start
                n.length = max(end - start, 1.0 / 32)
                return n
            }
        }
    }

    /// Moves starts (and ends) to the nearest step of `grid` beats; `strength` 0–1 moves part way.
    mutating func quantize(grid: Double, strength: Double = 1, tracks names: [String]? = nil) throws {
        guard grid >= 1.0 / 32, grid <= 4 else { throw Problem("The grid must be between 1/32 and 4 beats.") }
        let s = min(max(strength, 0), 1)
        for i in try indices(names) {
            tracks[i].notes = tracks[i].notes.map { note in
                var n = note
                let start = note.beat + ((note.beat / grid).rounded() * grid - note.beat) * s
                var end = note.end + ((note.end / grid).rounded() * grid - note.end) * s
                if end - start < grid * 0.5 { end = start + grid }
                n.beat = start
                n.length = end - start
                return n
            }
            tracks[i].sortNotes()
        }
    }

    /// Keeps bars `from` to `to` (1-based), moved to the start.
    mutating func keepBars(from: Int, to: Int) throws {
        guard from >= 1, to >= from else { throw Problem("Give bars as from ≤ to, starting at 1.") }
        let start = Double(from - 1) * beatsPerBar
        let end = Double(to) * beatsPerBar
        for i in tracks.indices {
            tracks[i].notes = tracks[i].notes.compactMap { note in
                guard note.beat >= start - 1e-6, note.beat < end - 1e-6 else { return nil }
                var n = note
                n.beat -= start
                n.length = min(n.length, end - note.beat)
                return n
            }
            tracks[i].sustain = tracks[i].sustain.compactMap { span in
                guard span.end > start, span.start < end else { return nil }
                return PedalSpan(start: max(span.start, start) - start, end: min(span.end, end) - start)
            }
        }
        let carried = chords.last { $0.beat <= start + 1e-6 }
        chords = chords.filter { $0.beat > start + 1e-6 && $0.beat < end - 1e-6 }.map { ChordChange(beat: $0.beat - start, symbol: $0.symbol) }
        if let carried { chords.insert(ChordChange(beat: 0, symbol: carried.symbol), at: 0) }
    }

    /// Plays the music `times` times through.
    mutating func repeatAll(_ times: Int) throws {
        guard (2...16).contains(times) else { throw Problem("Repeat 2 to 16 times.") }
        let length = Double(barCount) * beatsPerBar
        for i in tracks.indices {
            let notes = tracks[i].notes
            let sustain = tracks[i].sustain
            for time in 1..<times {
                let offset = Double(time) * length
                tracks[i].notes += notes.map { var n = $0; n.beat += offset; return n }
                tracks[i].sustain += sustain.map { PedalSpan(start: $0.start + offset, end: $0.end + offset) }
            }
        }
        let once = chords
        for time in 1..<times { chords += once.map { ChordChange(beat: $0.beat + Double(time) * length, symbol: $0.symbol) } }
    }

    // MARK: Loudness

    /// Scales velocities by `factor`, or sets them all to `value`.
    mutating func velocity(scale factor: Double?, set value: Int?, tracks names: [String]?) throws {
        for i in try indices(names) {
            tracks[i].notes = tracks[i].notes.map { note in
                var n = note
                if let value { n.velocity = value }
                if let factor { n.velocity = Int((Double(n.velocity) * factor).rounded()) }
                n.velocity = min(max(n.velocity, 1), 127)
                return n
            }
        }
    }

    // MARK: Tracks and hands

    mutating func removeTracks(_ names: [String]) throws {
        let gone = Set(try indices(names))
        guard gone.count < tracks.count else { throw Problem("That would leave no tracks.") }
        tracks = tracks.enumerated().filter { !gone.contains($0.offset) }.map(\.element)
    }

    mutating func keepTracks(_ names: [String]) throws {
        let kept = Set(try indices(names))
        tracks = tracks.enumerated().filter { kept.contains($0.offset) }.map(\.element)
    }

    /// Splits a track in two at a key: notes at or above it go to "<name> right hand", below to
    /// "<name> left hand".
    mutating func splitHands(_ name: String, at split: Int = 60) throws {
        let index = try indices([name])[0]
        let source = tracks[index]
        var right: [Note] = []
        var left: [Note] = []
        for note in source.notes {
            if note.midi >= split { right.append(note) } else { left.append(note) }
        }
        var rightTrack = source
        rightTrack.id = UUID()
        rightTrack.name = source.name + " right hand"
        rightTrack.notes = right
        rightTrack.sortNotes()
        var leftTrack = source
        leftTrack.id = UUID()
        leftTrack.name = source.name + " left hand"
        leftTrack.notes = left
        leftTrack.sortNotes()
        tracks.replaceSubrange(index...index, with: [rightTrack, leftTrack].filter { !$0.notes.isEmpty })
    }

    /// Keeps one hand: the tracks whose names say so, or else each piano track split at middle C.
    mutating func keepHand(right: Bool) throws {
        let word = right ? "right" : "left"
        if !tracks.contains(where: { $0.name.lowercased().contains(word) }) {
            for track in tracks where !track.isDrums && (track.range.map { $0.lowerBound < 60 && $0.upperBound >= 60 } ?? false) {
                try splitHands(track.name)
            }
        }
        let kept = tracks.filter { $0.name.lowercased().contains(word) }
        guard !kept.isEmpty else { throw Problem("No \(word)-hand part could be found.") }
        tracks = kept
    }

    // MARK: Simplifying

    /// The top line only: at any moment, the highest note sounding. A melody from chords.
    mutating func melodyOnly(tracks names: [String]?) throws {
        for i in try indices(names) where !tracks[i].isDrums {
            tracks[i].notes = Self.skyline(tracks[i].notes)
        }
    }

    static func skyline(_ notes: [Note]) -> [Note] {
        let groups = Dictionary(grouping: notes) { ($0.beat * 48).rounded() }
        let tops = groups.values.compactMap { $0.max { $0.midi < $1.midi } }.sorted { $0.beat < $1.beat }
        var line: [Note] = []
        for note in tops {
            if var last = line.last, last.end > note.beat + 1e-6 {
                // A lower note under a held higher one is not melody.
                if note.midi < last.midi && last.end >= note.end - 1e-6 { continue }
                last.length = note.beat - last.beat
                line[line.count - 1] = last
                if last.length < 1e-6 { line.removeLast() }
            }
            line.append(note)
        }
        return line
    }

    /// Makes it easier to play.
    /// - 1: no grace notes or ornaments, notes on the sixteenth grid, chords of four notes at most.
    /// - 2: also, the highest track keeps its top line and the others play a chord of at most three
    ///   notes, held, where the harmony changes, on the eighth grid.
    /// - 3: the melody on the eighth grid with nothing shorter, and the accompaniment the root
    ///   alone, once a chord.
    mutating func simplify(level: Int, tracks names: [String]? = nil) throws {
        guard (1...3).contains(level) else { throw Problem("Simplify levels are 1, 2 and 3.") }
        let chosen = try indices(names).filter { !tracks[$0].isDrums }
        if chords.isEmpty, level >= 2 { detectChords() }
        // The melody is in the track that sits highest.
        let melody = chosen.max { average(tracks[$0]) < average(tracks[$1]) }
        for i in chosen {
            var notes = tracks[i].notes.filter { $0.length >= 0.124 || !hasNeighbour($0, in: tracks[i].notes) }
            notes = Self.snapped(notes, grid: level == 1 ? 0.25 : 0.5)
            notes = Self.capChords(notes, at: level == 1 ? 4 : 3)
            if level >= 2 {
                if i == melody && chosen.count > 1 || (chosen.count == 1 && level >= 2) {
                    notes = Self.skyline(notes)
                    if level == 3 { notes = notes.map { var n = $0; n.length = max(n.length, 0.5); return n } }
                    notes = Self.skyline(notes)
                } else {
                    notes = blockChords(range: tracks[i].range ?? 48...60, rootsOnly: level == 3)
                }
            }
            tracks[i].notes = notes
            tracks[i].sortNotes()
        }
        if chosen.count == 1, level >= 2, let only = chosen.first {
            // A single piano track: the tune on top, and a simple left hand under it.
            var left = tracks[only]
            left.id = UUID()
            left.name = tracks[only].name + " left hand"
            left.notes = blockChords(range: 43...59, rootsOnly: level == 3)
            if !left.notes.isEmpty {
                tracks[only].name += tracks[only].name.lowercased().contains("right") ? "" : " right hand"
                tracks.insert(left, at: only + 1)
            }
        }
    }

    private func average(_ track: Track) -> Double {
        guard !track.notes.isEmpty else { return 0 }
        return Double(track.notes.map(\.midi).reduce(0, +)) / Double(track.notes.count)
    }

    private func hasNeighbour(_ note: Note, in notes: [Note]) -> Bool {
        notes.contains { $0 != note && abs($0.beat - note.end) < 1e-3 }
    }

    static func snapped(_ notes: [Note], grid: Double) -> [Note] {
        var seen = Set<String>()
        return notes.compactMap { note in
            var n = note
            n.beat = (note.beat / grid).rounded() * grid
            n.length = max((note.end / grid).rounded() * grid - n.beat, grid)
            let id = "\(n.beat)-\(n.midi)"
            guard seen.insert(id).inserted else { return nil }
            return n
        }
    }

    /// At most `count` notes at once: the top and bottom, then the ones nearest the top.
    static func capChords(_ notes: [Note], at count: Int) -> [Note] {
        let groups = Dictionary(grouping: notes) { ($0.beat * 48).rounded() }
        return groups.values.flatMap { group -> [Note] in
            guard group.count > count else { return group }
            let sorted = group.sorted { $0.midi < $1.midi }
            return [sorted[0]] + sorted.suffix(count - 1)
        }.sorted(by: Track.order)
    }

    /// A held chord (or its root) for each chord symbol, placed in `range`.
    private func blockChords(range: ClosedRange<Int>, rootsOnly: Bool) -> [Note] {
        let end = Double(barCount) * beatsPerBar
        var notes: [Note] = []
        var previous: [Int] = []
        for (index, change) in chords.enumerated() {
            guard let chord = ChordSymbol(change.symbol) else { continue }
            let until = index + 1 < chords.count ? chords[index + 1].beat : end
            guard until > change.beat else { continue }
            if rootsOnly {
                let root = Voicing.place(chord.bass ?? chord.root, near: max(range.lowerBound, 36) + 6)
                notes.append(Note(beat: change.beat, length: until - change.beat, midi: root, velocity: 70))
            } else {
                let pcs = [chord.root, (chord.root + chord.third) % 12, (chord.root + chord.fifth) % 12]
                let voicing = Voicing.closest(pcs, to: previous, centre: min(max((range.lowerBound + range.upperBound) / 2, 50), 64))
                previous = voicing
                notes += voicing.map { Note(beat: change.beat, length: until - change.beat, midi: $0, velocity: 70) }
            }
        }
        return notes
    }

    // MARK: Harmony

    /// Sets the chord symbols from a chart ("C | Am7 | Dm7 G7 | C").
    mutating func setChords(_ chart: String) throws {
        do {
            chords = try ChordChart.parse(chart, beatsPerBar: beatsPerBar)
        } catch let problem as ChordChart.Problem {
            throw Problem(problem.message)
        }
    }

    /// Works out a chord symbol for each half bar from the notes sounding (drums left out), and
    /// keeps a change only where the chord changes.
    mutating func detectChords(every step: Double? = nil) {
        let step = step ?? max(beatsPerBar / 2, 1)
        // The tune passes through notes that are not the chord, so the highest track counts half.
        let pitched = tracks.filter { !$0.isDrums && !$0.notes.isEmpty }
        let top = pitched.count > 1 ? pitched.max { average($0) < average($1) }?.id : nil
        let all = pitched.flatMap { track in track.notes.map { (note: $0, weight: track.id == top ? 0.5 : 1.0) } }
        var found: [ChordChange] = []
        var at = 0.0
        let end = Double(barCount) * beatsPerBar
        while at < end - 1e-6 {
            let window = all.filter { $0.note.beat < at + step - 1e-6 && $0.note.end > at + 1e-6 }
            // Weight the notes by how long they sound in the window; the lowest is the bass.
            if !window.isEmpty {
                var weight: [Int: Double] = [:]
                for (note, w) in window {
                    weight[note.midi % 12, default: 0] += (min(note.end, at + step) - max(note.beat, at)) * w
                }
                let heaviest = weight.values.max() ?? 0
                let strong = weight.filter { $0.value >= heaviest * 0.35 }.map(\.key)
                let bass = window.min { $0.note.midi < $1.note.midi }.map(\.note.midi) ?? 48
                let notes = [bass] + strong.map { 60 + $0 }
                if let name = ChordNamer.name(of: notes)?.name {
                    let symbol = Self.plainSymbol(name, flats: key.prefersFlats)
                    if ChordSymbol(symbol) != nil, found.last?.symbol != symbol { found.append(ChordChange(beat: at, symbol: symbol)) }
                }
            }
            at += step
        }
        chords = found
    }

    /// Writes an accompaniment from the chord symbols, as a new track (replacing one of the same
    /// name). Styles:
    /// - `block`: the chord held, in close position.
    /// - `shell`: root, third and seventh in the left hand, held (jazz ballads, big bands).
    /// - `rootless`: the left-hand jazz voicings (3-5-7-9 or 7-9-3-5), voice-led, on the Charleston
    ///   rhythm (beat 1, and the "and" of 2).
    /// - `ballad`: rootless voicings held a whole chord, with the root low on the first beat.
    /// - `stride`: root low on 1 and 3, the chord in the middle on 2 and 4.
    /// - `bossa`: root and fifth in the bass, the chord on the bossa nova syncopation.
    /// - `arpeggio`: the chord broken in eighths.
    /// - `walking`: a walking bass line, four to the bar, approaching each change by a half step.
    mutating func comp(style: String, name: String? = nil, target: PartTarget = .keys, sound: String? = nil) throws {
        guard !chords.isEmpty else { throw Problem("There are no chord symbols; set them first (or detect them).") }
        let styles = ["block", "shell", "rootless", "ballad", "stride", "bossa", "arpeggio", "walking"]
        guard styles.contains(style) else { throw Problem("Comp styles are " + styles.joined(separator: ", ") + ".") }
        let end = Double(barCount) * beatsPerBar
        var notes: [Note] = []
        var previous: [Int] = []
        let bar = beatsPerBar
        for (index, change) in chords.enumerated() {
            guard let chord = ChordSymbol(change.symbol) else { continue }
            let until = index + 1 < chords.count ? chords[index + 1].beat : end
            guard until > change.beat + 1e-6 else { continue }
            let length = until - change.beat
            let next = index + 1 < chords.count ? ChordSymbol(chords[index + 1].symbol) : nil
            let root = chord.root
            let bassPc = chord.bass ?? root
            func add(_ beat: Double, _ len: Double, _ pitches: [Int], _ velocity: Int = 72) {
                let start = change.beat + beat
                guard start < until - 1e-6 else { return }
                notes += pitches.map { Note(beat: start, length: min(len, until - start), midi: $0, velocity: velocity) }
            }
            let seventh = chord.seventh ?? (chord.intervals.contains(9) ? 9 : (chord.hasMinorThird ? 10 : 11))
            switch style {
            case "block":
                let voicing = Voicing.closest(chord.pitchClasses.prefix(4).map { $0 }, to: previous, centre: 60)
                previous = voicing
                add(0, length, voicing)
            case "shell":
                let low = Voicing.place(bassPc, near: 43)
                let upper = Voicing.closest([(root + chord.third) % 12, (root + seventh) % 12], to: previous, centre: 54)
                previous = upper
                add(0, length, [low] + upper.filter { $0 > low })
            case "rootless", "ballad":
                let ninth = chord.ninth ?? 14
                let fifth = chord.intervals.contains(21) ? 21 : chord.fifth
                let formA = [chord.third, fifth, seventh, ninth].map { (root + $0) % 12 }
                let voicing = Voicing.closest(formA, to: previous, centre: 57, spread: 12)
                previous = voicing
                if style == "ballad" {
                    add(0, length, [Voicing.place(bassPc, near: 40)], 68)
                    add(0, length, voicing, 64)
                } else {
                    // Charleston: on 1 for a beat and a half... cut short, and on the "and" of 2.
                    var at = 0.0
                    while at < length - 1e-6 {
                        add(at, 0.9, voicing, 74)
                        if at + 1.5 < length - 1e-6 { add(at + 1.5, 0.45, voicing, 66) }
                        at += bar
                    }
                }
            case "stride":
                let voicing = Voicing.closest(chord.pitchClasses.prefix(4).map { $0 }, to: previous, centre: 55)
                previous = voicing
                var at = 0.0
                var low = true
                while at < length - 1e-6 {
                    if low {
                        let pc = at.truncatingRemainder(dividingBy: bar) >= bar / 2 - 1e-6 ? (root + chord.fifth) % 12 : bassPc
                        let bass = Voicing.place(pc, near: 38)
                        add(at, 0.9, [bass, bass + 12].filter { $0 <= 52 }, 80)
                    } else {
                        add(at, 0.9, voicing, 68)
                    }
                    low.toggle()
                    at += 1
                }
            case "bossa":
                let voicing = Voicing.closest(chord.pitchClasses.prefix(4).map { $0 }, to: previous, centre: 58)
                previous = voicing
                var at = 0.0
                while at < length - 1e-6 {
                    add(at, 1.4, [Voicing.place(bassPc, near: 40)], 76)
                    add(at + 1.5, 0.5, [Voicing.place((root + chord.fifth) % 12, near: 40)], 70)
                    add(at + 2, 1.4, [Voicing.place(bassPc, near: 40)], 72)
                    add(at + 3.5, 0.5, [Voicing.place((root + chord.fifth) % 12, near: 40)], 68)
                    for hit in [0.0, 1.5, 2.5, 3.0] where hit < bar { add(at + hit, 0.45, voicing, hit == 0 ? 66 : 60) }
                    at += bar
                }
            case "arpeggio":
                let voicing = Voicing.closest(chord.pitchClasses.prefix(4).map { $0 }, to: previous, centre: 55)
                previous = voicing
                let pattern = voicing + voicing.dropFirst().dropLast().reversed()
                var at = 0.0
                var i = 0
                while at < length - 1e-6 {
                    add(at, 0.5, [pattern[i % pattern.count]], i % 4 == 0 ? 74 : 64)
                    i += 1
                    at += 0.5
                }
            default: // walking
                var at = 0.0
                var current = previous.first ?? Voicing.place(bassPc, near: 38)
                let target = next.map { Voicing.place($0.bass ?? $0.root, near: current) } ?? Voicing.place(bassPc, near: 38)
                let beats = Int(length.rounded())
                let tones = [chord.third, chord.fifth, 12, chord.fifth].map { root + $0 }
                var step = 0
                while at < length - 1e-6 {
                    let pitch: Int
                    if step == 0 {
                        pitch = Voicing.place(bassPc, near: current)
                    } else if step == beats - 1 {
                        // A half step into the next chord, from above or below.
                        pitch = target + (current > target ? 1 : -1)
                    } else {
                        pitch = Voicing.place(tones[(step - 1) % tones.count] % 12, near: current)
                    }
                    current = min(max(pitch, 28), 52)
                    add(at, 0.95, [current], step == 0 ? 82 : 72)
                    step += 1
                    at += 1
                }
                previous = [current]
            }
        }
        let trackName = name ?? (style == "walking" ? "Walking bass" : "Comping (\(style))")
        let track = Track(name: trackName, target: target, sound: sound, notes: notes)
        if let existing = trackIndex(named: trackName), Self.fold(tracks[existing].name) == Self.fold(trackName) {
            tracks[existing] = Track(id: tracks[existing].id, name: trackName, target: target,
                                     sound: sound ?? tracks[existing].sound, notes: notes)
        } else {
            tracks.append(track)
        }
    }
}

/// Placing chords on the keyboard.
enum Voicing {
    /// The note of pitch class `pc` nearest `centre`.
    static func place(_ pc: Int, near centre: Int) -> Int {
        let pc = ((pc % 12) + 12) % 12
        let base = centre - ((centre % 12) + 12) % 12 + pc
        return [base - 12, base, base + 12].min { abs($0 - centre) < abs($1 - centre) } ?? base
    }

    /// The pitch classes stacked upward, in the inversion that moves least from `previous` (or sits
    /// nearest `centre` if there is none), within `spread` semitones of `centre` on average.
    static func closest(_ pcs: [Int], to previous: [Int], centre: Int, spread: Int = 12) -> [Int] {
        guard !pcs.isEmpty else { return [] }
        var best: [Int] = []
        var bestCost = Double.infinity
        for rotation in 0..<pcs.count {
            let order = Array(pcs[rotation...] + pcs[..<rotation])
            for octave in [-1, 0, 1] {
                var notes: [Int] = []
                var last = place(order[0], near: centre - 5) + octave * 12
                notes.append(last)
                for pc in order.dropFirst() {
                    var note = place(pc, near: last)
                    while note <= last { note += 12 }
                    notes.append(note)
                    last = note
                }
                let mean = Double(notes.reduce(0, +)) / Double(notes.count)
                var cost = abs(mean - Double(centre)) * (previous.isEmpty ? 1 : 0.35)
                if mean - Double(centre) > Double(spread) || Double(centre) - mean > Double(spread) { cost += 50 }
                if !previous.isEmpty {
                    let prevMean = Double(previous.reduce(0, +)) / Double(previous.count)
                    cost += abs(mean - prevMean)
                }
                if cost < bestCost {
                    bestCost = cost
                    best = notes
                }
            }
        }
        return best
    }
}

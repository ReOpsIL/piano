import ChordTheory

/// Writes a file's notes as a score.
///
/// The steps, each the simplest that reads well for piano music:
///  * **A beat to write on.** A file must set a tempo, and either a time signature (a take played
///    to the click has one) or notes that keep to a grid of sixteenths or triplets. A take played
///    freely keeps no beat, and guessing one would print nonsense, so it is refused.
///  * **The grid.** Each quarter note is sixteenths or triplet eighths, whichever its starts and
///    ends fit better, and every time snaps to it.
///  * **Staves.** A track that keeps to one side of middle C goes to that staff whole (a melody
///    dipping below C4 stays in the treble); otherwise each note goes by its pitch.
///  * **Voices.** Notes that start and end together are a chord. A staff has up to two voices,
///    the upper with its stems up; a third layer is cut short where the next note starts.
///  * **Note values.** Within a beat any value fits; across beats, only values that start on a
///    beat and end within the bar (a half, a dotted quarter, a whole on one). Anything else is tied.
///  * **Spelling.** Notes in the key are spelled by it; the others sharp in sharp keys and flat in
///    flat ones, with the leading note of a minor key raised. Without a key signature the key is
///    found from the notes (Krumhansl and Kessler's profiles).
///  * **Chords.** What the accompaniment holds at each beat, named by `ChordNamer`; a melody track
///    is left out, and notes that only fill in the chord before them do not change it.
public enum Transcriber {
    /// Share of onsets that must keep to the grid for a file with no time signature.
    static let onGridShare = 0.85
    /// How far from the grid an onset may be and still count as on it, in quarter notes.
    static let gridTolerance = 0.03

    public static func problem(with input: ScoreInput) -> ScoreProblem? {
        guard !input.notes.isEmpty else { return .noNotes }
        guard input.hasTempo else { return .noTempo }
        if input.meter == nil && !keepsToGrid(input.notes) { return .playedFreely }
        return nil
    }

    /// True when most onsets sit on sixteenths or triplet eighths.
    static func keepsToGrid(_ notes: [ScoreInput.Note]) -> Bool {
        let near = notes.filter { note in
            [4.0, 3.0].contains { division in
                let scaled = note.beat * division
                return abs(scaled - scaled.rounded()) / division <= gridTolerance
            }
        }.count
        return Double(near) >= onGridShare * Double(notes.count)
    }

    public static func score(of input: ScoreInput) -> Score? {
        guard problem(with: input) == nil else { return nil }
        let numerator = max(input.meter?.numerator ?? 4, 1)
        let denominator = [1, 2, 4, 8, 16].contains(input.meter?.denominator ?? 4) ? input.meter?.denominator ?? 4 : 4
        let barUnits = numerator * ScoreUnits.perQuarter * 4 / denominator
        let compound = denominator == 8 && numerator % 3 == 0 && numerator > 3
        let beatUnits = compound ? 18 : ScoreUnits.perQuarter * 4 / denominator

        // The grid, and every note on it.
        let (notes, triplets) = quantize(input.notes, allowTriplets: !compound && beatUnits >= 12)
        guard let last = notes.map({ $0.end }).max() else { return nil }
        let bars = max(1, (last + barUnits - 1) / barUnits)

        let key = input.key ?? estimateKey(input.notes)
        let speller = Speller(fifths: key.fifths, minor: key.minor)

        // The chords first: a note outside the key is spelled by the chord it sounds in.
        let chords = nameChords(input.notes, notes: notes, beatUnits: beatUnits, total: bars * barUnits)
        let spell = { (midi: Int, start: Int) -> ScoreNote in
            speller.note(midi, chord: chords.last { $0.start <= start })
        }
        let rhythm = Rhythm(barUnits: barUnits, beatUnits: beatUnits, compound: compound, triplets: triplets)
        var staves: [ScoreStaff] = []
        let byStaff = assignStaves(notes)
        for (index, clef) in [ScoreStaff.Clef.treble, .bass].enumerated() {
            let voices = assignVoices(byStaff[index])
            var written: [[ScoreEvent]] = []
            for (number, voice) in voices.enumerated() where number == 0 || !voice.isEmpty {
                written.append(rhythm.write(voice, total: bars * barUnits, spell: spell, isFirstVoice: number == 0))
            }
            var staff = ScoreStaff(clef: clef, voices: written)
            markAccidentals(&staff, barUnits: barUnits, speller: speller)
            staves.append(staff)
        }

        return Score(numerator: numerator, denominator: denominator, barUnits: barUnits, beatUnits: beatUnits,
                     fifths: key.fifths, minor: key.minor, bars: bars, staves: staves, chords: chords,
                     tripletQuarters: triplets, tempos: input.tempos)
    }

    // MARK: The grid

    struct Placed: Equatable {
        var start: Int, end: Int, midi: Int, track: Int
    }

    /// Snaps every start and end to sixteenths, or to triplet eighths in a quarter they fit better.
    static func quantize(_ notes: [ScoreInput.Note], allowTriplets: Bool) -> ([Placed], Set<Int>) {
        let unit = Double(ScoreUnits.perQuarter)
        // The times in each quarter, as fractions of it.
        var times: [Int: [Double]] = [:]
        for note in notes {
            for time in [note.beat, note.beat + note.length] {
                let quarter = Int((time + 1e-6).rounded(.down))
                times[quarter, default: []].append(time - Double(quarter))
            }
        }
        var triplets = Set<Int>()
        if allowTriplets {
            for (quarter, fractions) in times {
                let error = { (division: Double) in
                    fractions.reduce(0.0) { sum, f in sum + abs(f * division - (f * division).rounded()) / division }
                }
                if error(3) + 1e-6 < error(4) { triplets.insert(quarter) }
            }
        }
        let snap = { (time: Double) -> Int in
            let quarter = Int((time + 1e-6).rounded(.down))
            let step = triplets.contains(quarter) ? 4 : 3
            let units = ((time - Double(quarter)) * unit / Double(step)).rounded() * Double(step)
            return quarter * ScoreUnits.perQuarter + Int(units)
        }
        let placed = notes.map { note -> Placed in
            let start = snap(max(note.beat, 0))
            var end = snap(max(note.beat + note.length, 0))
            if end <= start {
                end = start + (triplets.contains(start / ScoreUnits.perQuarter) ? 4 : 3)
            }
            return Placed(start: start, end: end, midi: note.midi, track: note.track)
        }
        return (placed, triplets)
    }

    // MARK: Staves and voices

    /// Treble (0) and bass (1).
    static func assignStaves(_ notes: [Placed]) -> [[Placed]] {
        var tracks: [Int: [Int]] = [:]
        for note in notes { tracks[note.track, default: []].append(note.midi) }
        var whole: [Int: Int] = [:]
        for (track, pitches) in tracks {
            let sorted = pitches.sorted()
            let median = sorted[sorted.count / 2]
            if let low = sorted.first, low >= 55, median >= 60 { whole[track] = 0 }
            if let high = sorted.last, high <= 64, median < 60 { whole[track] = 1 }
        }
        var staves: [[Placed]] = [[], []]
        for note in notes {
            staves[whole[note.track] ?? (note.midi >= 60 ? 0 : 1)].append(note)
        }
        return staves
    }

    struct Chord: Equatable {
        var start: Int, end: Int
        var pitches: [Int]  // lowest first
    }

    /// Up to two voices, the upper first. Notes that start and end together are one chord.
    static func assignVoices(_ notes: [Placed]) -> [[Chord]] {
        var grouped: [[Int]: [Int]] = [:]
        for note in notes { grouped[[note.start, note.end], default: []].append(note.midi) }
        let chords = grouped.map { Chord(start: $0.key[0], end: $0.key[1], pitches: Array(Set($0.value)).sorted()) }
            .sorted { ($0.start, -($0.pitches.last ?? 0)) < ($1.start, -($1.pitches.last ?? 0)) }
        var voices: [[Chord]] = [[], []]
        for chord in chords {
            let free = voices.map { ($0.last?.end ?? 0) <= chord.start }
            let target: Int
            if free[0] && free[1] {
                // Both free: the upper voice, unless a chord above already starts here.
                let above = voices[0].last.map { $0.start == chord.start } ?? false
                target = above ? 1 : 0
            } else if free[0] {
                target = 0
            } else if free[1] {
                target = 1
            } else {
                // A third layer: the voice that ends first gives way, or takes it in if it starts here too.
                let first = (voices[0].last?.end ?? 0) <= (voices[1].last?.end ?? 0) ? 0 : 1
                guard var previous = voices[first].last else { continue }
                if previous.start == chord.start {
                    previous.pitches = Array(Set(previous.pitches + chord.pitches)).sorted()
                    previous.end = min(previous.end, chord.end)
                    voices[first][voices[first].count - 1] = previous
                    continue
                }
                previous.end = chord.start
                voices[first][voices[first].count - 1] = previous
                target = first
            }
            voices[target].append(chord)
        }
        return upperFirst(voices)
    }

    /// Where the two voices sound together, the higher is the upper voice, whichever came in first:
    /// a held bass under a line that enters after it keeps its stems down. Each stretch in which the
    /// voices overlap is swapped as a whole, so a voice stays one voice through it.
    static func upperFirst(_ voices: [[Chord]]) -> [[Chord]] {
        guard voices.count == 2, !voices[1].isEmpty else { return voices }
        let tagged = (voices[0].map { (voice: 0, chord: $0) } + voices[1].map { (voice: 1, chord: $0) })
            .sorted { $0.chord.start < $1.chord.start }
        var result: [[Chord]] = [[], []]
        var cluster: [(voice: Int, chord: Chord)] = []
        var clusterEnd = Int.min
        func flush() {
            let mean = { (v: Int) -> Double? in
                let pitches = cluster.filter { $0.voice == v }.flatMap(\.chord.pitches)
                return pitches.isEmpty ? nil : Double(pitches.reduce(0, +)) / Double(pitches.count)
            }
            let swap = (mean(0).flatMap { upper in mean(1).map { upper < $0 } }) ?? false
            for item in cluster { result[swap ? 1 - item.voice : item.voice].append(item.chord) }
            cluster = []
        }
        for item in tagged {
            if !cluster.isEmpty && item.chord.start >= clusterEnd { flush() }
            cluster.append(item)
            clusterEnd = max(clusterEnd == Int.min ? item.chord.end : clusterEnd, item.chord.end)
            if cluster.count == 1 { clusterEnd = item.chord.end }
        }
        flush()
        return result.map { $0.sorted { $0.start < $1.start } }
    }

    // MARK: Spelling

    struct Speller {
        static let naturals = [0, 2, 4, 5, 7, 9, 11]
        let fifths: Int
        let minor: Bool
        /// The key signature's alteration of each letter, C to B.
        let keyAlter: [Int]
        let tonicLetter: Int

        init(fifths: Int, minor: Bool) {
            self.fifths = fifths
            self.minor = minor
            var alter = [Int](repeating: 0, count: 7)
            let sharps = [3, 0, 4, 1, 5, 2, 6]  // F C G D A E B
            let flats = [6, 2, 5, 1, 4, 0, 3]   // B E A D G C F
            for i in 0..<min(abs(fifths), 7) {
                if fifths > 0 { alter[sharps[i]] = 1 } else { alter[flats[i]] = -1 }
            }
            keyAlter = alter
            // The major key's tonic letter, a fifth (four letters) up for each sharp; minor is two below.
            let major = ((fifths * 4) % 7 + 7) % 7
            tonicLetter = minor ? (major + 5) % 7 : major
        }

        /// The letter (C = 0) and alteration of a pitch class.
        func spell(_ pitchClass: Int) -> (letter: Int, alter: Int) {
            let pc = ((pitchClass % 12) + 12) % 12
            let inKey = { (letter: Int, offset: Int) in ((Self.naturals[letter] + keyAlter[letter] + offset) % 12 + 12) % 12 == pc }
            if let letter = (0..<7).first(where: { inKey($0, 0) }) { return (letter, keyAlter[letter]) }
            // The leading note of a minor key: the letter below the tonic, raised.
            if minor {
                let leading = (tonicLetter + 6) % 7
                if inKey(leading, 1) { return (leading, keyAlter[leading] + 1) }
            }
            let sharp = (0..<7).first { inKey($0, 1) }
            let flat = (0..<7).first { inKey($0, -1) }
            let preferFlat: Bool
            if fifths != 0 {
                preferFlat = fifths < 0
            } else {
                // C major and A minor: C♯, E♭, F♯, A♭ (G♯ in minor, above), B♭.
                preferFlat = pc == 3 || pc == 8 || pc == 10
            }
            if preferFlat, let flat { return (flat, keyAlter[flat] - 1) }
            if let sharp { return (sharp, keyAlter[sharp] + 1) }
            if let flat { return (flat, keyAlter[flat] - 1) }
            return (0, 0)
        }

        /// A note outside the key, spelled as the interval it makes with the chord's root: the
        /// major seventh of A minor is G♯, the flat fifth of F♯ diminished is C, the blue third of C is E♭.
        func spell(_ pitchClass: Int, chord: ScoreChord) -> (letter: Int, alter: Int)? {
            let pc = ((pitchClass % 12) + 12) % 12
            let interval = ((pc - chord.root) % 12 + 12) % 12
            let name = chord.name
            let flatFifth = name.contains("dim") || name.contains("♭5") || name.contains("m7♭5")
            let sharpFifth = name.contains("aug") || name.contains("♯5")
            let steps: Int
            switch interval {
            case 0: steps = 0
            case 1, 2: steps = 1
            case 3, 4: steps = 2
            case 5: steps = 3
            case 6: steps = flatFifth ? 4 : 3
            case 7: steps = 4
            case 8: steps = sharpFifth ? 4 : 5
            case 9: steps = name.contains("dim7") ? 6 : 5
            default: steps = 6
            }
            let root = spell(chord.root)
            let letter = (root.letter + steps) % 7
            var alter = pc - Self.naturals[letter]
            if alter > 6 { alter -= 12 }
            if alter < -6 { alter += 12 }
            return abs(alter) <= 1 ? (letter, alter) : nil
        }

        func note(_ midi: Int, chord: ScoreChord? = nil) -> ScoreNote {
            var (letter, alter) = spell(midi)
            if alter != keyAlter[letter], let chord, let byChord = spell(midi, chord: chord) {
                (letter, alter) = byChord
            }
            let octave = (midi - alter - Self.naturals[letter]) / 12 - 1
            return ScoreNote(midi: midi, step: octave * 7 + letter, alter: alter, accidental: nil)
        }
    }

    /// The key, from how long each pitch class sounds.
    static func estimateKey(_ notes: [ScoreInput.Note]) -> (fifths: Int, minor: Bool) {
        let major = [6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88]
        let minorProfile = [6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17]
        var weight = [Double](repeating: 0, count: 12)
        for note in notes { weight[((note.midi % 12) + 12) % 12] += max(note.length, 0.1) }
        guard weight.contains(where: { $0 > 0 }) else { return (0, false) }
        func correlation(_ profile: [Double], _ tonic: Int) -> Double {
            let rotated = (0..<12).map { profile[(($0 - tonic) % 12 + 12) % 12] }
            let mx = weight.reduce(0, +) / 12, my = rotated.reduce(0, +) / 12
            var num = 0.0, dx = 0.0, dy = 0.0
            for i in 0..<12 {
                num += (weight[i] - mx) * (rotated[i] - my)
                dx += (weight[i] - mx) * (weight[i] - mx)
                dy += (rotated[i] - my) * (rotated[i] - my)
            }
            return dx > 0 && dy > 0 ? num / (dx * dy).squareRoot() : 0
        }
        var best = (score: -2.0, tonic: 0, minor: false)
        for tonic in 0..<12 {
            for isMinor in [false, true] {
                let score = correlation(isMinor ? minorProfile : major, tonic)
                if score > best.score + 1e-9 { best = (score, tonic, isMinor) }
            }
        }
        // Sharps of the major key (or the relative major), from -5 (D♭) to 6 (F♯).
        let majorTonic = best.minor ? (best.tonic + 3) % 12 : best.tonic
        var fifths = (majorTonic * 7) % 12
        if fifths > 6 { fifths -= 12 }
        return (fifths, best.minor)
    }

    /// Prints each accidental the key and the bar do not already say. A tied note carries its own.
    static func markAccidentals(_ staff: inout ScoreStaff, barUnits: Int, speller: Speller) {
        // Both voices share a staff's accidentals: walk them together, in time order.
        var order: [(voice: Int, index: Int)] = []
        for (v, voice) in staff.voices.enumerated() {
            for i in voice.indices where !voice[i].isRest { order.append((v, i)) }
        }
        order.sort { (staff.voices[$0.voice][$0.index].start, $0.voice) < (staff.voices[$1.voice][$1.index].start, $1.voice) }
        var bar = -1
        var current: [Int: Int] = [:]  // step -> alteration in force
        for (v, i) in order {
            let event = staff.voices[v][i]
            if event.start / barUnits != bar {
                bar = event.start / barUnits
                current = [:]
            }
            for n in event.notes.indices {
                var note = staff.voices[v][i].notes[n]
                let inForce = current[note.step] ?? speller.keyAlter[((note.step % 7) + 7) % 7]
                if !note.tiedFromPrevious && note.alter != inForce {
                    note.accidental = note.alter
                    current[note.step] = note.alter
                }
                staff.voices[v][i].notes[n] = note
            }
        }
    }

    // MARK: Chords

    /// A chord name wherever the harmony changes, at most one a beat.
    static func nameChords(_ source: [ScoreInput.Note], notes: [Placed], beatUnits: Int, total: Int) -> [ScoreChord] {
        // A melody: the highest track of several that plays one note at a time.
        let tracks = Set(notes.map(\.track))
        var melody: Int?
        if tracks.count > 1 {
            var best: (Int, Double)?
            for track in tracks {
                let mine = notes.filter { $0.track == track }
                let starts = Dictionary(grouping: mine, by: \.start)
                let together = Double(starts.values.filter { $0.count > 1 }.count) / Double(max(starts.count, 1))
                let pitches = mine.map(\.midi).sorted()
                let median = Double(pitches[pitches.count / 2])
                if together < 0.15, median > (best?.1 ?? -1) { best = (track, median) }
            }
            melody = best?.0
        }
        let accompaniment = notes.filter { $0.track != melody }
        var chords: [ScoreChord] = []
        var held = Set<Int>()
        var name: String?
        var beat = 0
        while beat < total {
            let end = beat + beatUnits
            let inBeat = { (note: Placed) in (note.start <= beat && note.end > beat) || (note.start >= beat && note.start < end) }
            var sounding = accompaniment.filter(inBeat)
            // An accompaniment too thin to name a chord (a left hand of two notes under a right hand
            // that spells the harmony out) takes the melody's notes as well.
            if Set(sounding.map { $0.midi % 12 }).count < 3 { sounding = notes.filter(inBeat) }
            let classes = Set(sounding.map { $0.midi % 12 })
            defer { beat = end }
            // Too little to name, or only filling in the chord already named.
            if classes.count < 3 || (name != nil && classes.isSubset(of: held)) { continue }
            guard let named = ChordNamer.name(of: sounding.map(\.midi))?.name, !named.contains("–") else { continue }
            held = classes
            if named != name {
                name = named
                chords.append(ScoreChord(start: beat, name: named, root: ScoreChord.root(of: named)))
            }
        }
        return chords
    }
}

// MARK: - Note values

/// Splits a voice into written events: bars, beats, ties and rests.
struct Rhythm {
    let barUnits: Int
    let beatUnits: Int
    let compound: Bool
    let triplets: Set<Int>

    /// Plain values, longest first: whole, dotted half, half, dotted quarter, quarter, dotted
    /// eighth, eighth, sixteenth.
    static let values = [48, 36, 24, 18, 12, 9, 6, 3]

    func write(_ chords: [Transcriber.Chord], total: Int, spell: (Int, Int) -> ScoreNote, isFirstVoice: Bool) -> [ScoreEvent] {
        var events: [ScoreEvent] = []
        var at = 0
        func rest(until end: Int) {
            while at < end {
                let barEnd = (at / barUnits + 1) * barUnits
                let stop = min(end, barEnd)
                if at % barUnits == 0 && stop == barEnd {
                    events.append(ScoreEvent(start: at, duration: barUnits, value: .whole, dots: 0, triplet: false, notes: [],
                                             wholeBar: true))
                } else {
                    for (start, length) in pieces(from: at, to: stop, isRest: true) {
                        events.append(event(start, length, notes: []))
                    }
                }
                at = stop
            }
        }
        for chord in chords {
            guard chord.end > at else { continue }
            if chord.start > at { rest(until: chord.start) }
            let start = max(chord.start, at)
            let spelled = chord.pitches.map { spell($0, start) }
            var written: [ScoreEvent] = []
            var from = start
            while from < chord.end {
                let barEnd = (from / barUnits + 1) * barUnits
                let stop = min(chord.end, barEnd)
                for (s, length) in pieces(from: from, to: stop, isRest: false) {
                    written.append(event(s, length, notes: spelled))
                }
                from = stop
            }
            for i in written.indices {
                for n in written[i].notes.indices {
                    written[i].notes[n].tiedToNext = i < written.count - 1
                    written[i].notes[n].tiedFromPrevious = i > 0
                }
            }
            events += written
            at = chord.end
        }
        // The rest of the last bar; a second voice is left silent rather than filled with rests.
        if isFirstVoice { rest(until: total) }
        return events
    }

    private func event(_ start: Int, _ length: Int, notes: [ScoreNote]) -> ScoreEvent {
        let (value, dots, triplet) = Self.describe(length, tripletQuarter: triplets.contains(start / ScoreUnits.perQuarter))
        return ScoreEvent(start: start, duration: length, value: value, dots: dots, triplet: triplet, notes: notes)
    }

    static func describe(_ length: Int, tripletQuarter: Bool) -> (NoteValue, Int, Bool) {
        switch length {
        case 4 where tripletQuarter: return (.eighth, 0, true)
        case 8 where tripletQuarter: return (.quarter, 0, true)
        case 48: return (.whole, 0, false)
        case 36: return (.half, 1, false)
        case 24: return (.half, 0, false)
        case 18: return (.quarter, 1, false)
        case 12: return (.quarter, 0, false)
        case 9: return (.eighth, 1, false)
        case 6: return (.eighth, 0, false)
        default: return (.sixteenth, 0, false)
        }
    }

    /// The written pieces of a stretch within one bar, longest first where the beat allows.
    func pieces(from start: Int, to end: Int, isRest: Bool) -> [(Int, Int)] {
        var result: [(Int, Int)] = []
        var at = start
        while at < end {
            let length = choose(at: at, remaining: end - at, isRest: isRest)
            result.append((at, length))
            at += length
        }
        return result
    }

    private func choose(at: Int, remaining: Int, isRest: Bool) -> Int {
        let quarter = at / ScoreUnits.perQuarter
        let offset = at % ScoreUnits.perQuarter
        // In a triplet quarter: triplet eighths and quarters, never across the quarter.
        if triplets.contains(quarter) && !(offset == 0 && remaining >= ScoreUnits.perQuarter) {
            let room = min(remaining, ScoreUnits.perQuarter - offset)
            return room >= 8 ? 8 : min(room, 4)
        }
        let pos = at % barUnits
        let inBeat = pos % beatUnits
        for d in Self.values where d <= remaining {
            if inBeat != 0 {
                // Off the beat: only to the end of it.
                guard d <= beatUnits - inBeat else { continue }
                // Not into a triplet quarter part way.
                if crossesTriplet(at, d) { continue }
                return d
            }
            guard pos + d <= barUnits else { continue }
            if crossesTriplet(at, d) { continue }
            if d <= beatUnits { return d }
            // Longer than a beat, from a beat.
            let beats = Double(d) / Double(beatUnits)
            if compound {
                if d % beatUnits == 0 && (d < 2 * beatUnits || pos % (2 * beatUnits) == 0 || d == barUnits) { return d }
                continue
            }
            if d == 18 && beatUnits == 12 && !isRest { return d }  // a dotted quarter, from a beat
            if d == 18 { continue }
            if beats.rounded() != beats { continue }
            if d == 48 && pos != 0 { continue }
            if d == 36 && pos != 0 && !(barUnits == 48 && pos == 12 && !isRest) { continue }
            // Rests show the middle of a 4/4 bar.
            if isRest && barUnits == 48 && d == 24 && pos != 0 && pos != 24 { continue }
            return d
        }
        return min(remaining, 3)
    }

    /// True when a piece from `at` lasting `d` would end inside a triplet quarter, or cover one only in part.
    private func crossesTriplet(_ at: Int, _ d: Int) -> Bool {
        let end = at + d
        let first = at / ScoreUnits.perQuarter, last = (end - 1) / ScoreUnits.perQuarter
        for q in first...last where triplets.contains(q) {
            let qStart = q * ScoreUnits.perQuarter, qEnd = qStart + ScoreUnits.perQuarter
            if at > qStart || end < qEnd { return true }
        }
        return false
    }
}

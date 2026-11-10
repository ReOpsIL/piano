/// Chooses a grip for a chord, the way a guitarist would.
///
/// In standard tuning the band guitarist's own shape comes first (`BandGrips`), so the fretboard
/// and the band agree. It competes with every grip a hand can make in a four-fret window, all
/// scored by the same rules, and wins unless it leaves out a note the player holds or puts the wrong
/// note in the bass: a player who holds C/E wants E under the hand, which the band leaves to its
/// bass player. In other tunings, and on a bass, the search is all there is.
///
/// The rules, in order of weight:
///  * Every note of the chord sounds. The fifth may be left out, as players do.
///  * The lowest note is the bass of the chord.
///  * No string is skipped in the middle of the grip, which the picking hand cannot avoid.
///  * More strings ring fuller, open strings ring in the first position, and the hand stays where
///    it was and low on the neck.
public enum GripChooser {
    /// The grip for `chord`.
    /// - Parameters:
    ///   - played: pitch classes the player holds that the grip should also sound; by default the
    ///     chord's own.
    ///   - handFret: where the hand was, so a progression stays in one place; nil for no preference.
    ///   - frets: the highest fret to use.
    public static func grip(for chord: GuitarChord, tuning: Tuning = .standard, family: GripFamily = .open,
                            handFret: Int? = nil, frets: Int = 15, played: Set<Int>? = nil) -> Grip? {
        let wanted = played ?? chord.classes
        let optional = chord.optionalClasses
        var best: (grip: Grip, cost: Double)?
        func consider(_ grip: Grip, bonus: Double) {
            guard grip.isPlayable, grip.highestFret <= frets else { return }
            let cost = Self.cost(of: grip, wanted: wanted, optional: optional, bass: chord.bass, handFret: handFret) - bonus
            if best == nil || cost < best!.cost { best = (grip, cost) }
        }
        if tuning.strings == BandGrips.open {
            for shapeFamily in family == .open ? [GripFamily.open, .barre] : [family] {
                let shape = BandGrips.frets(for: chord, family: shapeFamily, handFret: handFret ?? 0)
                consider(Grip(frets: shape, tuning: tuning, chord: chord), bonus: shapeFamily == family ? bandBonus : bandBonus - 1)
            }
        }
        for grip in search(classes: wanted, tuning: tuning, frets: frets) {
            consider(grip, bonus: 0)
        }
        guard var chosen = best?.grip else { return nil }
        chosen.chord = chord
        return chosen
    }

    /// The grip for the notes a player holds: the chord they make, gripped so it sounds every one
    /// of their pitch classes. Two notes (an interval or a power chord) are gripped as they are.
    public static func grip(forPitches pitches: [Int], tuning: Tuning = .standard, handFret: Int? = nil,
                            frets: Int = 15) -> Grip? {
        let classes = Set(pitches.map { (($0 % 12) + 12) % 12 })
        guard let lowest = pitches.min(), !classes.isEmpty else { return nil }
        if let chord = GuitarChord(pitches: pitches) {
            return grip(for: chord, tuning: tuning, handFret: handFret, frets: frets, played: classes)
        }
        var best: (grip: Grip, cost: Double)?
        for grip in search(classes: classes, tuning: tuning, frets: frets) where grip.isPlayable {
            let cost = Self.cost(of: grip, wanted: classes, optional: [], bass: lowest % 12, handFret: handFret)
            if best == nil || cost < best!.cost { best = (grip, cost) }
        }
        return best?.grip
    }

    // MARK: Scoring

    /// What the band's own shape is worth: enough to beat any grip that sounds the same notes,
    /// never enough to leave out a note or put the wrong one in the bass.
    static let bandBonus = 4.0

    static func cost(of grip: Grip, wanted: Set<Int>, optional: Set<Int>, bass: Int, handFret: Int?) -> Double {
        var cost = 0.0
        let classes = grip.classes
        for missing in wanted.subtracting(classes) {
            cost += optional.contains(missing) ? 3 : 12
        }
        // Notes the player does not hold, such as the colour a jazz grip adds.
        cost += Double(classes.subtracting(wanted).count) * 5
        if let low = grip.bass, low % 12 != bass { cost += 7 }

        let sounding = grip.frets.indices.filter { grip.frets[$0] != nil }
        if let first = sounding.first, let last = sounding.last {
            let skipped = (first...last).filter { grip.frets[$0] == nil }.count
            cost += Double(skipped) * 4
        }
        cost -= Double(sounding.count) * 1.0

        let position = grip.lowestFret
        if position <= 3 {
            cost -= Double(grip.frets.filter { $0 == 0 }.count) * 0.4
        } else if grip.frets.contains(0) {
            // Open strings high up the neck: possible, but a stretch of the ear and the hand.
            cost += 1.5
        }
        cost += Double(position) * 0.15
        cost += Double(max(0, grip.span - 3)) * 0.8
        if let handFret, position > 0 { cost += Double(abs(position - max(1, handFret))) * 0.3 }
        return cost
    }

    // MARK: Search

    /// Every playable grip that sounds only `classes`, with its fretted notes within four frets and
    /// none above `frets`. Strings may be left unplayed below and above the grip, and at most one
    /// in its middle. At least three strings sound (two for a two-note chord, or on a bass).
    static func search(classes: Set<Int>, tuning: Tuning, frets: Int) -> [Grip] {
        let strings = tuning.stringCount
        let minimum = min(classes.count, tuning.isBass ? 2 : 3, strings)
        let options: [[Int?]] = (0..<strings).map { string in
            [nil] + (0...frets).filter { classes.contains((tuning.strings[string] + $0) % 12) }.map { $0 }
        }
        var results: [Grip] = []
        var current: [Int?] = []
        current.reserveCapacity(strings)
        /// `pending` counts strings left out since the last one that sounds: a gap if another
        /// sounds above them, the strings above the grip if none does. `low` and `high` are the
        /// fretted range so far, which may not pass four frets.
        func extend(_ string: Int, sounding: Int, gaps: Int, pending: Int, low: Int, high: Int) {
            if string == strings {
                guard sounding >= minimum else { return }
                let grip = Grip(frets: current, tuning: tuning)
                if grip.isPlayable { results.append(grip) }
                return
            }
            for choice in options[string] {
                guard let fret = choice else {
                    current.append(nil)
                    extend(string + 1, sounding: sounding, gaps: gaps, pending: sounding > 0 ? pending + 1 : 0, low: low, high: high)
                    current.removeLast()
                    continue
                }
                guard gaps + pending <= 1 else { continue }
                let newLow = fret > 0 ? min(low, fret) : low
                let newHigh = fret > 0 ? max(high, fret) : high
                guard newLow > newHigh || newHigh - newLow <= 3 else { continue }
                current.append(fret)
                extend(string + 1, sounding: sounding + 1, gaps: gaps + pending, pending: 0, low: newLow, high: newHigh)
                current.removeLast()
            }
        }
        extend(0, sounding: 0, gaps: 0, pending: 0, low: 1000, high: -1000)
        return results
    }
}

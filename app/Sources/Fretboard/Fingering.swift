/// Where a guitarist's left hand plays a line of notes, or the notes of one moment.
///
/// A note can be played on several strings, so a line has many fingerings. A player keeps the
/// hand in one position, four frets under four fingers, and shifts only when the line leaves it.
/// `line` finds the fingering a player would choose by dynamic programming (Viterbi) over every
/// place each note can be played and every position of the hand:
///  * Shifting the hand costs a fixed amount and a little more for each fret it travels.
///  * A note under the hand costs nothing; one a fret beyond the four fingers is a stretch.
///  * Open strings are free in the first positions, where they ring and rest the hand, and cost a
///    little higher up, where they sound out of place.
///  * Lower frets win a tie, as do neighbouring strings.
/// Notes off the neck are moved by octaves until they fit, and marked as moved.
public enum Fingering {
    // MARK: Costs

    static let shiftCost = 2.0
    static let shiftPerFret = 0.5
    static let stretchCost = 1.5
    static let openLowBonus = 0.5
    static let openHighCost = 1.2
    static let fretCost = 0.03
    static let stringJumpCost = 0.1
    /// The highest position counted as low, where open strings are welcome.
    static let lowPosition = 4

    /// A fingering for `pitches` played one after another.
    /// - Parameters:
    ///   - frets: the highest fret to use.
    ///   - startHand: where the hand is before the first note (the fret under the index finger),
    ///     so a line carries on from the last; nil to start where the line is easiest.
    public static func line(_ pitches: [Int], tuning: Tuning, frets: Int = 22, startHand: Int? = nil) -> [FretPosition] {
        guard !pitches.isEmpty else { return [] }
        let maxHand = max(1, frets)

        // Every (place, hand) a note can be played with, and what that costs on its own.
        struct State {
            var place: FretPosition
            var hand: Int
            var cost: Double
        }
        let columns: [[State]] = pitches.map { pitch in
            let fitted = tuning.fitted(pitch, frets: frets)
            var states: [State] = []
            for place in tuning.positions(of: fitted.midi, frets: frets) {
                var place = place
                place.octaveShift = fitted.octaves
                if place.fret == 0 {
                    for hand in 1...maxHand {
                        states.append(State(place: place, hand: hand,
                                            cost: hand <= lowPosition ? -openLowBonus : openHighCost))
                    }
                } else {
                    // The index finger from a fret behind the note (a reach back) to four behind (a stretch).
                    for hand in max(1, place.fret - 4)...min(maxHand, place.fret + 1) {
                        let reach = place.fret - hand
                        var fingered = place
                        fingered.finger = min(max(reach + 1, 1), 4)
                        let cost = (reach == 4 || reach == -1 ? stretchCost : 0) + fretCost * Double(place.fret)
                        states.append(State(place: fingered, hand: hand, cost: cost))
                    }
                }
            }
            return states
        }
        guard columns.allSatisfy({ !$0.isEmpty }) else { return [] }

        func shift(_ from: Int, _ to: Int) -> Double {
            from == to ? 0 : shiftCost + shiftPerFret * Double(abs(from - to))
        }

        var totals = columns[0].map { state in
            state.cost + (startHand.map { shift($0, state.hand) } ?? 0.1 * Double(state.hand))
        }
        var back: [[Int]] = [Array(repeating: -1, count: columns[0].count)]
        for column in 1..<columns.count {
            let previous = columns[column - 1]
            var next = [Double](repeating: .infinity, count: columns[column].count)
            var links = [Int](repeating: 0, count: columns[column].count)
            for (index, state) in columns[column].enumerated() {
                for (from, before) in previous.enumerated() {
                    let total = totals[from] + shift(before.hand, state.hand)
                        + stringJumpCost * Double(abs(before.place.string - state.place.string)) + state.cost
                    if total < next[index] {
                        next[index] = total
                        links[index] = from
                    }
                }
            }
            totals = next
            back.append(links)
        }

        guard var index = totals.indices.min(by: { totals[$0] < totals[$1] }) else { return [] }
        var result: [FretPosition] = []
        for column in stride(from: columns.count - 1, through: 0, by: -1) {
            var place = columns[column][index].place
            place.hand = columns[column][index].hand
            result.append(place)
            index = back[column][index]
        }
        return result.reversed()
    }

    /// Places notes sounding together, each on its own string, lower notes on lower strings,
    /// in the tightest place for the hand and near `handFret`. With more notes than strings the
    /// highest are kept, the line a soloist follows. Notes off the neck are moved by octaves.
    public static func together(_ pitches: [Int], tuning: Tuning, frets: Int = 22, handFret: Int? = nil) -> [FretPosition] {
        var fitted: [(midi: Int, octaves: Int)] = []
        for pitch in pitches.sorted() {
            let fit = tuning.fitted(pitch, frets: frets)
            if !fitted.contains(where: { $0.midi == fit.midi }) { fitted.append(fit) }
        }
        if fitted.count > tuning.stringCount { fitted = Array(fitted.suffix(tuning.stringCount)) }
        guard !fitted.isEmpty else { return [] }

        var best: (places: [FretPosition], cost: Double)?
        var chosen: [FretPosition] = []
        func cost(of places: [FretPosition]) -> Double {
            let held = places.map(\.fret).filter { $0 > 0 }
            let low = held.min() ?? 0, high = held.max() ?? 0
            var cost = Double(max(0, high - low - 3)) * 5 + Double(max(0, held.count - 4)) * 5
            cost += Double(low) * 0.1
            cost -= Double(places.filter { $0.fret == 0 }.count) * (low <= lowPosition ? 0.4 : -0.3)
            if let handFret, low > 0 { cost += Double(abs(low - handFret)) * 0.2 }
            return cost
        }
        func extend(_ note: Int, above string: Int) {
            if note == fitted.count {
                let total = cost(of: chosen)
                if best == nil || total < best!.cost { best = (chosen, total) }
                return
            }
            for place in tuning.positions(of: fitted[note].midi, frets: frets) where place.string > string {
                var place = place
                place.octaveShift = fitted[note].octaves
                chosen.append(place)
                extend(note + 1, above: place.string)
                chosen.removeLast()
            }
        }
        extend(0, above: -1)

        guard var places = best?.places else {
            // No way to give each note its own string in order: each where it is lowest.
            return fitted.compactMap { fit in
                tuning.positions(of: fit.midi, frets: frets).min { $0.fret < $1.fret }.map {
                    var place = $0
                    place.octaveShift = fit.octaves
                    return place
                }
            }
        }
        // Fingers from the lowest fret held, one a fret.
        let low = places.map(\.fret).filter { $0 > 0 }.min() ?? 0
        for index in places.indices where places[index].fret > 0 {
            places[index].finger = min(places[index].fret - low + 1, 4)
            places[index].hand = low
        }
        return places
    }
}

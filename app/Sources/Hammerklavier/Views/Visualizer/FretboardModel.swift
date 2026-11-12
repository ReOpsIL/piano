import Foundation
import Fretboard
import Notation
import Observation

/// The fretboard's settings, saved with `@AppStorage` under these keys. A debug run can override
/// them (`HK_FRETBOARD`…) without saving anything.
enum FretboardSettings {
    static let modeKey = "fretboardMode"
    static let tuningKey = "fretboardTuning"
    static let leftHandedKey = "fretboardLeftHanded"
    static let fretsKey = "fretboardFrets"
    static let defaultFrets = 15

    /// Off unless the player has turned it on, so the window looks as it always did.
    static func mode(_ saved: String) -> FretboardMode {
        DebugLaunchOptions.fretboardMode ?? FretboardMode(rawValue: saved) ?? .off
    }

    static func tuning(_ saved: String) -> Tuning { Tuning.named(DebugLaunchOptions.fretboardTuning ?? saved) }

    static func leftHanded(_ saved: Bool) -> Bool { saved || DebugLaunchOptions.fretboardLeftHanded }

    static func frets(_ saved: Int) -> Int {
        NeckLayout.fretChoices.contains(saved) ? saved : defaultFrets
    }
}

/// What the fretboard shows, worked out from the keys held and the take playing.
///
/// It is updated by the view when the held keys change (the controller's monitoring poll already
/// reads them), so it costs nothing while the fretboard is off. It remembers where the hand is, so a
/// line and a run of chords stay in one place on the neck rather than jumping to wherever each note
/// or chord is easiest on its own.
///
/// Solo line: each note held, where the hand would play it, and the next notes of the take when one
/// is playing with a score, placed as the same hand would go on to play them. When the keys are let
/// go the last notes stay, dimmed, so the player can see where the hand was.
///
/// Chords: the grip of the chord held. As with the chord name, letting go of notes one at a time is
/// not a new chord, so the grip changes only when a note is added. A take with chord names shows
/// the next one.
///
/// While a dream plays and no key is held, it shows the dream instead: its phrase as the line and
/// its next certain notes, or the pad's chord as a grip with the next chord named.
@MainActor
@Observable
final class FretboardModel {
    /// Notes held now (or last held, when `isSounding` is false), where the hand plays them.
    private(set) var current: [FretPosition] = []
    /// The next notes of the take, in order.
    private(set) var upcoming: [FretPosition] = []
    /// The grip of the chord held, in Chords mode.
    private(set) var grip: Grip?
    /// The name of the take's next chord, in Chords mode while a take plays.
    private(set) var nextChord: String?
    /// Something is held right now.
    private(set) var isSounding = false

    @ObservationIgnored private var hand: Int?
    @ObservationIgnored private var previousNotes: [Int] = []
    @ObservationIgnored private var previousUpcoming: [Int] = []
    @ObservationIgnored private var gripNotes: Set<Int> = []
    @ObservationIgnored private var signature = ""
    @ObservationIgnored private var gripCache: [String: Grip] = [:]

    /// The take's note onsets, worked out once per score: when each starts, and its top note.
    @ObservationIgnored private var onsets: [(start: Int, top: Int)] = []
    @ObservationIgnored private var onsetsOf: String?

    /// How many of the take's next notes to show.
    static let upcomingCount = DreamNotes.upcomingCount

    /// Brings it up to date.
    /// - Parameters:
    ///   - notes: MIDI notes held now.
    ///   - upcoming: the take's next notes, or empty when none is playing.
    ///   - nextChord: the take's next chord name, if any.
    ///   - everyChangeIsNew: the notes are a dream's, which changes chord outright: in Chords mode
    ///     a chord with fewer notes is a new chord too, not fingers lifting.
    func update(notes: [Int], upcoming upcomingNotes: [Int], nextChord: String?, mode: FretboardMode,
                tuning: Tuning, frets: Int, everyChangeIsNew: Bool = false) {
        let settings = "\(mode.rawValue)|\(tuning.id)|\(frets)"
        if settings != signature {
            signature = settings
            reset()
        }
        let notes = notes.sorted()
        let changed = notes != previousNotes
        let upcomingChanged = upcomingNotes != previousUpcoming
        defer {
            previousNotes = notes
            previousUpcoming = upcomingNotes
        }
        if isSounding != !notes.isEmpty { isSounding = !notes.isEmpty }
        if self.nextChord != nextChord { self.nextChord = nextChord }

        switch mode {
        case .off:
            return
        case .solo:
            guard changed || upcomingChanged else { return }
            if notes.count == 1 {
                // The note and what follows as one line, so the hand is placed for what comes next.
                let line = Fingering.line(notes + upcomingNotes, tuning: tuning, frets: frets, startHand: hand)
                current = Array(line.prefix(1))
                upcoming = Array(line.dropFirst())
            } else if notes.count > 1 {
                if changed { current = Fingering.together(notes, tuning: tuning, frets: frets, handFret: hand) }
                upcoming = Fingering.line(upcomingNotes, tuning: tuning, frets: frets, startHand: handOf(current) ?? hand)
            } else {
                upcoming = Fingering.line(upcomingNotes, tuning: tuning, frets: frets, startHand: hand)
            }
            if !notes.isEmpty, let placed = handOf(current) { hand = placed }
        case .chords:
            guard changed else { return }
            let held = Set(notes)
            let added = everyChangeIsNew || !held.isSubset(of: gripNotes) || (previousNotes.isEmpty && !notes.isEmpty)
            guard added, notes.count >= 2 else { return }
            let gripFrets = min(frets, 15)
            let key = "\(Set(notes.map { $0 % 12 }).sorted())|\(notes[0] % 12)|\(hand ?? 0)|\(tuning.id)|\(gripFrets)"
            let chosen = gripCache[key] ?? GripChooser.grip(forPitches: notes, tuning: tuning, handFret: hand, frets: gripFrets)
            if let chosen {
                if gripCache.count > 256 { gripCache.removeAll() }
                gripCache[key] = chosen
                grip = chosen
                gripNotes = held
                if chosen.lowestFret > 0 { hand = chosen.lowestFret }
            }
        }
    }

    /// Forgets the hand and what was shown, as after a change of tuning.
    func reset() {
        current = []
        upcoming = []
        grip = nil
        hand = nil
        previousNotes = []
        previousUpcoming = []
        gripNotes = []
    }

    private func handOf(_ places: [FretPosition]) -> Int? {
        places.compactMap(\.hand).first ?? places.map(\.fret).filter { $0 > 0 }.min()
    }

    // MARK: The take

    /// The top notes of the next `count` onsets after `units` of `score`: the line a soloist
    /// follows. Notes carried on by a tie are not new notes.
    func upcomingNotes(in score: Score, named name: String, after units: Double, count: Int = upcomingCount) -> [Int] {
        let identity = "\(name)|\(score.totalUnits)|\(score.staves.count)"
        if onsetsOf != identity {
            onsetsOf = identity
            var tops: [Int: Int] = [:]
            for staff in score.staves {
                for voice in staff.voices {
                    for event in voice where !event.isRest {
                        for note in event.notes where !note.tiedFromPrevious {
                            tops[event.start] = max(tops[event.start] ?? Int.min, note.midi)
                        }
                    }
                }
            }
            onsets = tops.map { (start: $0.key, top: $0.value) }.sorted { $0.start < $1.start }
        }
        // Half a sixteenth of grace, so the note sounding now is not also the next one.
        let after = units + 1.5
        let first = onsets.partitionPoint { Double($0.start) <= after }
        return onsets[first...].prefix(count).map(\.top)
    }

    /// The name of the take's next chord after `units`.
    static func nextChord(in score: Score, after units: Double) -> String? {
        score.chords.first { Double($0.start) > units + 1.5 }?.name
    }

    // MARK: Spoken

    /// What the fretboard shows, for VoiceOver: "A on string 5, open. Next: B on string 5, fret 2…".
    func spoken(mode: FretboardMode, tuning: Tuning) -> String {
        func place(_ position: FretPosition) -> String {
            let number = tuning.stringCount - position.string
            let fret = position.fret == 0 ? "open" : "fret \(position.fret)"
            let moved = position.octaveShift > 0 ? ", up an octave" : position.octaveShift < 0 ? ", down an octave" : ""
            return "\(Tuning.noteName(position.midi)) on string \(number), \(fret)\(moved)"
        }
        switch mode {
        case .off:
            return "Fretboard off"
        case .solo:
            var parts: [String] = []
            if !current.isEmpty { parts.append((isSounding ? "" : "Last played: ") + current.map(place).joined(separator: "; ")) }
            if !upcoming.isEmpty { parts.append("Next: " + upcoming.map(place).joined(separator: "; ")) }
            return "Fretboard, \(tuning.name): " + (parts.isEmpty ? "play a note" : parts.joined(separator: ". "))
        case .chords:
            guard let grip else { return "Fretboard, \(tuning.name): play a chord" }
            let strings = grip.frets.indices.reversed().map { string -> String in
                let number = tuning.stringCount - string
                guard let fret = grip.frets[string] else { return "string \(number) not played" }
                return "string \(number) " + (fret == 0 ? "open" : "fret \(fret)")
            }
            let name = grip.chord?.name ?? "Chord"
            let next = nextChord.map { ". Next chord: \($0)" } ?? ""
            return "Fretboard, \(name) grip: " + strings.joined(separator: ", ") + next
        }
    }
}

extension Array {
    /// The index of the first element for which `belongs` is false, for an array where every
    /// element it is true for comes first.
    fileprivate func partitionPoint(_ belongs: (Element) -> Bool) -> Int {
        var low = 0, high = count
        while low < high {
            let middle = (low + high) / 2
            if belongs(self[middle]) { low = middle + 1 } else { high = middle }
        }
        return low
    }
}

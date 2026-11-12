import ChordTheory
import PianoEngine

/// What a dream plays now and next, in the terms the chord name and the fretboard read: notes.
///
/// The dream plays on the band's parts, so its notes never show as keys held. This reads them from
/// its events instead, so a player listening or playing along sees the chord the pad holds, named and
/// gripped, and the phrase as a line on the neck with the notes still to come.
package struct DreamNotes: Equatable {
    /// The phrase's notes begun last and still sounding, lowest first; empty in a rest.
    package var phrase: [Int] = []
    /// The top notes of the phrase's next onsets, only those certain to play: a forecast that may
    /// change is not shown as where the hand goes next.
    package var phraseNext: [Int] = []
    /// The chord the pad holds, root lowest; empty when stopped.
    package var chord: [Int] = []
    /// The name of the next chord, if one is due within the events read.
    package var nextChord: String?

    /// How many of the phrase's next notes are read.
    package static let upcomingCount = 5

    /// Notes begun within this of each other are one onset.
    private static let together = 0.06

    /// Reads them from the dream's events at `now` on its clock.
    package static func read(events: [hk_dream_event], now: Double, chordRoot: Int, chordNotes: UInt32,
                     upcomingCount: Int) -> DreamNotes {
        var result = DreamNotes()
        result.chord = pitches(root: chordRoot, notes: chordNotes)

        let phrase = Int32(HK_DREAM_PHRASE.rawValue)
        let sounding = events.filter { $0.kind == phrase && $0.at <= now && $0.at + Double($0.length) > now }
        if let latest = sounding.map(\.at).max() {
            result.phrase = sounding.filter { $0.at >= latest - together }.map { Int($0.midi) }.sorted()
        }

        let ahead = events.filter { $0.kind == phrase && $0.at > now && $0.certainty >= 0.999 }.sorted { $0.at < $1.at }
        var onsetAt = -Double.infinity
        for event in ahead {
            if event.at - onsetAt < together, let last = result.phraseNext.last {
                result.phraseNext[result.phraseNext.count - 1] = max(last, Int(event.midi))
            } else {
                guard result.phraseNext.count < upcomingCount else { break }
                result.phraseNext.append(Int(event.midi))
                onsetAt = event.at
            }
        }

        let chord = Int32(HK_DREAM_CHORD.rawValue)
        if let next = events.filter({ $0.kind == chord && $0.at > now }).min(by: { $0.at < $1.at }) {
            result.nextChord = name(root: Int(next.midi), notes: next.chord_notes)
        }
        return result
    }

    /// A chord given as pitch classes, as notes from its root (in the octave below middle C) up,
    /// so it is named and gripped with its root in the bass. Empty for no root or no notes.
    package static func pitches(root: Int, notes: UInt32) -> [Int] {
        guard (0..<12).contains(root), notes != 0 else { return [] }
        var result = [48 + root]
        for step in 1..<12 where notes & (1 << UInt32((root + step) % 12)) != 0 {
            result.append(48 + root + step)
        }
        return result
    }

    /// "A", "F♯m": the root and whether the third is major or minor.
    package static func plainName(root: Int, notes: UInt32) -> String {
        let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
        let minor = notes & (1 << UInt32((root + 3) % 12)) != 0 && notes & (1 << UInt32((root + 4) % 12)) == 0
        return names[((root % 12) + 12) % 12] + (minor ? "m" : "")
    }

    /// The chord's name as the chord display spells it, or the timeline's plainer name if no shape fits.
    package static func name(root: Int, notes: UInt32) -> String {
        ChordNamer.name(of: pitches(root: root, notes: notes))?.name ?? plainName(root: root, notes: notes)
    }
}

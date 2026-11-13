import ChordTheory
import Foundation
import Observation

/// The chord shown over the visualiser.
///
/// Letting go of a chord is not a new chord: fingers leave the keys one at a
/// time, and naming what remains would flicker through intervals. So the name
/// only changes when a note is added. It then stays until the next chord,
/// dimming a few seconds after the keys and the sustain pedal are released.
///
/// While a dream or the band plays and no key is held, it names their chord instead. Every change
/// of that is a new chord, since they change chords outright rather than lifting fingers.
@MainActor
@Observable
final class ChordDisplayModel {
    private(set) var chord: ChordName?
    /// True once the chord has been left alone for `holdTime`.
    private(set) var isDimmed = false

    @ObservationIgnored private var named: Set<Int> = []
    @ObservationIgnored private var previous: Set<Int> = []
    @ObservationIgnored private var releasedAt: Date?

    private static let holdTime: TimeInterval = 4

    /// Called by the monitoring poll with the keys held right now.
    /// - Parameter playing: the chord a dream or the band plays, named when no key is held; empty
    ///   when neither plays.
    func update(held: [Bool], sustain: Bool, playing: [Int] = [], now: Date) {
        var notes: Set<Int> = []
        for (index, isHeld) in held.enumerated() where isHeld { notes.insert(index + HammerklavierKeys.first) }
        let isPlayed = notes.isEmpty && !playing.isEmpty
        if isPlayed { notes = Set(playing) }

        if notes != previous {
            let addedNote = isPlayed || !notes.isSubset(of: named) || (previous.isEmpty && !notes.isEmpty)
            if addedNote, let name = ChordNamer.name(of: Array(notes)) {
                chord = name
                named = notes
            }
            previous = notes
        }

        let isSounding = !notes.isEmpty || sustain
        if isSounding {
            releasedAt = nil
            if isDimmed { isDimmed = false }
        } else if releasedAt == nil {
            releasedAt = now
        } else if let releasedAt, !isDimmed, now.timeIntervalSince(releasedAt) > Self.holdTime {
            isDimmed = true
        }
    }
}

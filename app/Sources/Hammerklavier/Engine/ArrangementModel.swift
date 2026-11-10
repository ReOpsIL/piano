import Arranger
import Foundation
import Observation

/// The take the assistant is arranging: tracks of notes, each with the part and sound that plays
/// it. It becomes a MIDI file only when it is played, saved or exported, so changing it never
/// touches what is sounding.
@MainActor
@Observable
final class ArrangementModel {
    private(set) var current: Arrangement?
    /// Goes up with every change, so the player knows to load it again.
    private(set) var revision = 0
    /// Where it was last saved, until it changes again.
    private(set) var savedURL: URL?
    /// The last thing worth telling the player about it.
    var message: String?
    /// The revision the take player holds, or -1.
    @ObservationIgnored var loadedRevision = -1

    var isEmpty: Bool { current == nil }

    func set(_ arrangement: Arrangement?) {
        current = arrangement
        revision += 1
        savedURL = nil
        message = nil
    }

    /// Changes the take; on an error nothing changes.
    func update(_ change: (inout Arrangement) throws -> Void) throws {
        guard var arrangement = current else { throw ArrangementMissing() }
        try change(&arrangement)
        set(arrangement)
    }

    func markSaved(_ url: URL) {
        savedURL = url
    }

    struct ArrangementMissing: Error, LocalizedError {
        var errorDescription: String? { "There is no take yet: write one, or attach a score or MIDI file." }
    }
}

extension PartTarget {
    /// The keyboard part, or nil for the keys.
    var keyboardPart: KeyboardPart? {
        switch self {
        case .keys: nil
        case .main: .main
        case .coupled: .coupled
        case .lower: .lower
        case .pedal: .pedal
        }
    }
}

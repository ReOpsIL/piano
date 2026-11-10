import Foundation

/// What the fretboard shows.
public enum FretboardMode: String, Sendable, CaseIterable, Identifiable {
    /// Hidden: the window as it was.
    case off
    /// The notes played, one by one, where a guitarist's hand would play them, with the next few
    /// notes of a take that is playing.
    case solo
    /// The chord played, as a grip.
    case chords

    public var id: String { rawValue }

    public var title: String {
        switch self {
        case .off: "Off"
        case .solo: "Solo Line"
        case .chords: "Chords"
        }
    }
}

/// Where things are along the neck, as fractions of its drawn length from the nut.
///
/// Real frets close up towards the body (each is 2^(-1/12) of the one before), which makes the
/// high frets too narrow to read at a glance. The drawing goes half way between real and even
/// spacing: the neck still looks like a neck, and the twentieth fret is still big enough to see.
public struct NeckLayout: Sendable, Equatable {
    /// Frets drawn, after the nut.
    public var frets: Int
    /// Strings drawn.
    public var strings: Int
    /// Drawn for a left-handed player: the nut on the right, as a left-hander sees the neck.
    public var leftHanded: Bool

    public init(frets: Int, strings: Int, leftHanded: Bool = false) {
        self.frets = max(1, frets)
        self.strings = max(1, strings)
        self.leftHanded = leftHanded
    }

    /// The fret counts a player can choose.
    public static let fretChoices = [12, 15, 17, 19, 22, 24]

    /// Frets with an inlay: a dot at 3, 5, 7, 9, 15, 17, 19 and 21, two at 12 and 24.
    public static func markers(at fret: Int) -> Int {
        switch fret % 12 {
        case 0 where fret > 0: 2
        case 3, 5, 7, 9: fret <= 21 ? 1 : 0
        default: 0
        }
    }

    /// The wire of `fret` (0 = the nut), from 0 at the nut to 1 at the last fret.
    public func wire(_ fret: Int) -> Double {
        let clamped = Double(min(max(fret, 0), frets))
        let real = (1 - pow(2, -clamped / 12)) / (1 - pow(2, -Double(frets) / 12))
        let even = clamped / Double(frets)
        let position = 0.5 * (real + even)
        return leftHanded ? 1 - position : position
    }

    /// Where a finger presses `fret`: the middle of the space behind its wire. An open string is
    /// marked just behind the nut, at -`nutSpace`, a share of the first fret's width.
    public func spot(_ fret: Int, nutSpace: Double = 0.45) -> Double {
        if fret <= 0 {
            let first = abs(wire(1) - wire(0))
            return wire(0) + (leftHanded ? 1 : -1) * first * nutSpace
        }
        return 0.5 * (wire(fret - 1) + wire(fret))
    }

    /// Where `string` lies across the neck, from 0 at the top edge to 1 at the bottom. The lowest
    /// string is at the bottom and the highest at the top, as tablature and chord books draw it.
    public func string(_ index: Int) -> Double {
        let margin = 0.5 / Double(strings)
        let step = strings > 1 ? (1 - 2 * margin) / Double(strings - 1) : 0
        return 1 - margin - Double(index) * step
    }
}

import SwiftUI

/// Drawbar conventions of the tonewheel organ.
///
/// Organists write a registration as nine digits, one per drawbar from 16'
/// down to 1' ("888000000" is the classic jazz/rock setting), and recognise
/// the bars by their cap colours: brown for the two sub-harmonic bars (16',
/// 5⅓'), white for the octaves of the fundamental (8', 4', 2', 1') and black
/// for the non-octave harmonics (2⅔', 1⅗', 1⅓').
enum DrawbarRegistration {
    /// The colour family of a drawbar cap.
    enum Cap: Sendable {
        case brown, white, black
    }

    /// Cap colours of the standard nine-bar set, in order.
    private static let standardCaps: [Cap] = [.brown, .brown, .white, .white, .black, .white, .black, .black, .white]

    /// Cap colours by parameter id (robust against a reordered table).
    private static let capsByID: [String: Cap] = [
        "drawbar_16": .brown, "drawbar_5_1_3": .brown,
        "drawbar_8": .white, "drawbar_4": .white, "drawbar_2": .white, "drawbar_1": .white,
        "drawbar_2_2_3": .black, "drawbar_1_3_5": .black, "drawbar_1_1_3": .black,
    ]

    /// Cap colour for a drawbar parameter id; unknown ids fall back to the
    /// standard pattern by position.
    static func cap(forID id: String, position: Int) -> Cap {
        capsByID[id] ?? standardCaps[((position % standardCaps.count) + standardCaps.count) % standardCaps.count]
    }

    /// The registration digits ("888000000"): each value rounded and clamped to 0...8.
    static func string(for values: [Float]) -> String {
        values.map { value in
            guard value.isFinite else { return "0" }
            return String(Int(value.rounded()).clamped(to: 0...8))
        }.joined()
    }

    /// The setting reached by dragging `translation` points from `start`,
    /// where `unit` points of travel is one step; pulling down (positive
    /// translation) pulls the bar out (louder). Snaps to integers.
    static func value(from start: Float, translation: CGFloat, unit: CGFloat, range: ClosedRange<Float>) -> Float {
        guard unit > 0 else { return start }
        let steps = (translation / unit).rounded()
        return (start + Float(steps)).rounded().clamped(to: range)
    }
}

extension DrawbarRegistration.Cap {
    /// Top/bottom colours of the cap's moulded plastic.
    var gradient: [Color] {
        switch self {
        case .brown: [Color(red: 0.50, green: 0.30, blue: 0.17), Color(red: 0.30, green: 0.16, blue: 0.08)]
        case .white: [Palette.ivoryTop, Palette.ivoryBottom]
        case .black: [Color(white: 0.24), Color(white: 0.06)]
        }
    }

    /// Colour of the footage engraved on the cap.
    var engraving: Color {
        switch self {
        case .brown: Color(red: 0.95, green: 0.86, blue: 0.72)
        case .white: Color(white: 0.18)
        case .black: Color(white: 0.85)
        }
    }
}

import Observation
import PianoEngine

/// The four keyboard parts, with stage-keyboard roles. The raw values match
/// `hk_part`.
package enum KeyboardPart: Int, CaseIterable, Identifiable, Codable, Sendable {
    case main, lower, coupled, pedal

    /// Left-to-right order on screen: the stacked pair first, then the split.
    package static let displayOrder: [KeyboardPart] = [.main, .coupled, .lower, .pedal]

    package var id: Int { rawValue }

    /// The C enum value used by the engine.
    package var cValue: hk_part { hk_part(UInt32(rawValue)) }

    /// Display name.
    package var title: String {
        switch self {
        case .main: "Main"
        case .lower: "Lower"
        case .coupled: "Coupled"
        case .pedal: "Pedal"
        }
    }

    /// One-line description of the role.
    package var role: String {
        switch self {
        case .main: "The main sound. Always plays."
        case .lower: "A sound below the split point."
        case .coupled: "A second sound stacked on Main."
        case .pedal: "A bass line: plays only the lowest note you hold."
        }
    }
}

/// How a part is played: the Swift mirror of `hk_part_settings`.
package struct PartLayout: Codable, Hashable, Sendable {
    package var enabled = false
    package var levelDb: Float = 0
    package var pan: Float = 0
    package var transpose = 0
    package var keyLow = Int(HK_FIRST_KEY)
    package var keyHigh = Int(HK_LAST_KEY)
    package var velocityLow = 1
    package var velocityHigh = 127
    package var receivePedals = true
    package var lowNotePriority = false

    /// A part playing the whole keyboard with nothing changed: Main's default.
    package static let wholeKeyboard: PartLayout = {
        var layout = PartLayout()
        layout.enabled = true
        return layout
    }()

    package init() {}

    package init(_ settings: hk_part_settings) {
        enabled = settings.enabled
        levelDb = settings.level_db
        pan = settings.pan
        transpose = Int(settings.transpose)
        keyLow = Int(settings.key_low)
        keyHigh = Int(settings.key_high)
        velocityLow = Int(settings.velocity_low)
        velocityHigh = Int(settings.velocity_high)
        receivePedals = settings.receive_pedals
        lowNotePriority = settings.low_note_priority
    }

    /// The C struct passed to the engine.
    package var cValue: hk_part_settings {
        hk_part_settings(enabled: enabled, level_db: levelDb, pan: pan, transpose: Int32(transpose),
                         key_low: Int32(keyLow), key_high: Int32(keyHigh),
                         velocity_low: Int32(velocityLow), velocity_high: Int32(velocityHigh),
                         receive_pedals: receivePedals, low_note_priority: lowNotePriority)
    }
}

import Observation
import PianoEngine

/// The four keyboard parts, with stage-keyboard roles. The raw values match
/// `hk_part`.
enum KeyboardPart: Int, CaseIterable, Identifiable, Codable, Sendable {
    case main, lower, coupled, pedal

    /// Left-to-right order on screen: the stacked pair first, then the split.
    static let displayOrder: [KeyboardPart] = [.main, .coupled, .lower, .pedal]

    var id: Int { rawValue }

    /// The C enum value used by the engine.
    var cValue: hk_part { hk_part(UInt32(rawValue)) }

    /// Display name.
    var title: String {
        switch self {
        case .main: "Main"
        case .lower: "Lower"
        case .coupled: "Coupled"
        case .pedal: "Pedal"
        }
    }

    /// One-line description of the role.
    var role: String {
        switch self {
        case .main: "The main sound. Always plays."
        case .lower: "A sound below the split point."
        case .coupled: "A second sound stacked on Main."
        case .pedal: "A bass line: plays only the lowest note you hold."
        }
    }
}

/// How a part is played: the Swift mirror of `hk_part_settings`.
struct PartLayout: Codable, Hashable, Sendable {
    var enabled = false
    var levelDb: Float = 0
    var pan: Float = 0
    var transpose = 0
    var keyLow = Int(HK_FIRST_KEY)
    var keyHigh = Int(HK_LAST_KEY)
    var velocityLow = 1
    var velocityHigh = 127
    var receivePedals = true
    var lowNotePriority = false

    /// A part playing the whole keyboard with nothing changed: Main's default.
    static let wholeKeyboard: PartLayout = {
        var layout = PartLayout()
        layout.enabled = true
        return layout
    }()

    init() {}

    init(_ settings: hk_part_settings) {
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
    var cValue: hk_part_settings {
        hk_part_settings(enabled: enabled, level_db: levelDb, pan: pan, transpose: Int32(transpose),
                         key_low: Int32(keyLow), key_high: Int32(keyHigh),
                         velocity_low: Int32(velocityLow), velocity_high: Int32(velocityHigh),
                         receive_pedals: receivePedals, low_note_priority: lowNotePriority)
    }
}

/// Everything needed to rebuild one part: how it is played and what it sounds
/// like. Values are keyed by stable parameter id, as in `UserPreset`.
struct PartPatch: Codable, Hashable, Sendable {
    var part: KeyboardPart
    var layout: PartLayout
    var parameters: [String: Float]
    /// Name of the preset the part was loaded from, shown on its card.
    var presetName: String?
    var presetKind: PresetKind?
}

/// One part as the UI sees it.
@MainActor
@Observable
final class PartModel: Identifiable {
    let part: KeyboardPart
    var layout = PartLayout()

    nonisolated var id: Int { part.rawValue }

    init(part: KeyboardPart) {
        self.part = part
    }
}

/// The preset state of a part while another part is selected. The controller's
/// `presetName`, `loadedPreset`, `isModified` and `baseline` always describe the
/// selected part; the rest are parked here.
struct PartPresetState {
    var presetName: String?
    var loadedPreset: PresetReference?
    var isModified = false
    var baseline: [Float]?
}

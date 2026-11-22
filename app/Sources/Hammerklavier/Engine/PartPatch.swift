import Observation
import PianoEngine
import Voicing

/// Everything needed to rebuild one part: how it is played and what it sounds
/// like. Values are keyed by stable parameter id, as in `UserPreset`.
struct PartPatch: Codable, Hashable, Sendable {
    var part: KeyboardPart
    var layout: PartLayout
    var parameters: [String: Float]
    /// Name of the preset the part was loaded from, shown on its card.
    var presetName: String?
    var presetKind: PresetKind?
    /// The part's per-key voicing (acoustic piano); nil if it has none or the file predates it.
    var voicing: PatchVoicing?
}

/// One part as the UI sees it.
@MainActor
@Observable
final class PartModel: Identifiable {
    let part: KeyboardPart
    var layout = PartLayout()

    package nonisolated var id: Int { part.rawValue }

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
    var baselineVoicing: PatchVoicing?
}

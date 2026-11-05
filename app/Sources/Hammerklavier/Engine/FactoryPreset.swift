import Foundation
import PianoEngine

/// A factory preset compiled into the engine.
struct FactoryPreset: Identifiable, Hashable, Sendable {
    let index: Int
    let name: String
    let description: String
    /// Library category ("Grand Pianos", ...). Categories are contiguous in
    /// engine order, which is also their display order.
    let category: String
    /// Search tags, trimmed and without empties.
    let tags: [String]
    /// The instrument the preset selects (unknown values read as acoustic).
    let instrument: Instrument
    /// True if the preset sets up more parts than Main.
    let isLayered: Bool

    var id: Int { index }

    /// Reads the factory preset list from the engine library. Presets without
    /// a name are skipped; a missing category files the preset under "Other".
    static func loadAll() -> [FactoryPreset] {
        EngineHandle.presetInfos().compactMap { index, info in
            let name = EngineHandle.string(info.name)
            guard !name.isEmpty else { return nil }
            let category = EngineHandle.string(info.category)
            return FactoryPreset(
                index: index,
                name: name,
                description: EngineHandle.string(info.description),
                category: category.isEmpty ? "Other" : category,
                tags: EngineHandle.string(info.tags)
                    .split(separator: ",")
                    .map { $0.trimmingCharacters(in: .whitespaces) }
                    .filter { !$0.isEmpty },
                instrument: Instrument(engineValue: info.instrument) ?? .acoustic,
                isLayered: info.layers > 0)
        }
    }
}

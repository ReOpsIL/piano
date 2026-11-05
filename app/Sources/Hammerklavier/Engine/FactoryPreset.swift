import PianoEngine

/// A factory preset compiled into the engine.
struct FactoryPreset: Identifiable, Hashable, Sendable {
    let index: Int
    let name: String
    let description: String

    var id: Int { index }

    /// Reads the factory preset list from the engine library.
    static func loadAll() -> [FactoryPreset] {
        (0..<Int(hk_preset_count())).compactMap { index in
            var info = hk_preset_info()
            guard hk_preset_get_info(Int32(index), &info), let name = info.name else { return nil }
            let description = info.description.map { String(cString: $0) } ?? ""
            return FactoryPreset(index: index, name: String(cString: name), description: description)
        }
    }
}

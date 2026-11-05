import Foundation

/// Where a preset comes from.
enum PresetKind: String, Codable, Sendable {
    /// Compiled into the engine (`hk_preset_get_info`).
    case factory
    /// Saved by the user in `UserPresets.json`.
    case user
}

/// A stable, persistable pointer to a preset: its kind plus its name.
///
/// Names (not indices) are stored so favourites and recents survive presets
/// being reordered or inserted in a later engine version; a reference whose
/// preset no longer exists simply resolves to nothing and is not shown.
struct PresetReference: Codable, Hashable, Sendable {
    var kind: PresetKind
    var name: String
}

/// Decodes a `PresetReference` without failing on unknown data, so one
/// unreadable entry (an unknown `kind` from a newer app version, a missing
/// field) is dropped instead of invalidating the whole favourites file.
struct LenientPresetReference: Decodable {
    let value: PresetReference?

    private enum CodingKeys: String, CodingKey { case kind, name }

    init(from decoder: any Decoder) throws {
        let container = try? decoder.container(keyedBy: CodingKeys.self)
        let kind = (try? container?.decode(String.self, forKey: .kind)).flatMap { PresetKind(rawValue: $0) }
        let name = try? container?.decode(String.self, forKey: .name)
        if let kind, let name, !name.isEmpty {
            value = PresetReference(kind: kind, name: name)
        } else {
            value = nil
        }
    }
}

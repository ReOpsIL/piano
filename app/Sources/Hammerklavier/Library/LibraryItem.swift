import Foundation

/// One entry of the preset library: a factory or user preset reduced to what
/// the browser shows and searches.
///
/// The search key is folded once, at construction, so filtering while typing
/// is a handful of substring tests per item rather than repeated Unicode
/// folding of every description.
struct LibraryItem: Identifiable, Hashable, Sendable {
    let reference: PresetReference
    let description: String
    let category: String
    let tags: [String]
    let instrument: Instrument
    /// Factory preset index, nil for user presets.
    let factoryIndex: Int?
    /// Folded "name category tags description instrument" text for matching.
    let searchKey: String

    var id: PresetReference { reference }
    var name: String { reference.name }
    var isUser: Bool { reference.kind == .user }

    /// Category used for user presets in the sidebar and in sections.
    static let userCategory = "User Presets"

    init(factory preset: FactoryPreset) {
        self.init(reference: PresetReference(kind: .factory, name: preset.name),
                  description: preset.description,
                  category: preset.category,
                  tags: preset.tags,
                  instrument: preset.instrument,
                  factoryIndex: preset.index)
    }

    init(user preset: UserPreset) {
        let instrument = preset.parameters["instrument"]
            .flatMap { Instrument(rawValue: Int($0.rounded())) } ?? .acoustic
        let description = preset.basedOn.map { "Your preset, saved from “\($0)”." } ?? "Your preset."
        self.init(reference: PresetReference(kind: .user, name: preset.name),
                  description: description,
                  category: Self.userCategory,
                  tags: ["user"],
                  instrument: instrument,
                  factoryIndex: nil)
    }

    private init(reference: PresetReference, description: String, category: String,
                 tags: [String], instrument: Instrument, factoryIndex: Int?) {
        self.reference = reference
        self.description = description
        self.category = category
        self.tags = tags
        self.instrument = instrument
        self.factoryIndex = factoryIndex
        self.searchKey = LibrarySearch.fold(
            ([reference.name, category] + tags + [description, instrument.title]).joined(separator: " "))
    }
}

/// An entry of the library sidebar.
enum LibrarySection: Hashable, Sendable {
    case all
    case favorites
    case recent
    /// One engine category, by name.
    case category(String)
    case user

    var title: String {
        switch self {
        case .all: "All Presets"
        case .favorites: "Favorites"
        case .recent: "Recent"
        case .category(let name): name
        case .user: LibraryItem.userCategory
        }
    }

    /// SF Symbol for the sidebar. Known engine categories get a fitting glyph;
    /// categories added by a later engine fall back to a folder.
    var symbol: String {
        switch self {
        case .all: "square.grid.2x2"
        case .favorites: "star"
        case .recent: "clock.arrow.circlepath"
        case .user: "person.crop.circle"
        case .category(let name): Self.categorySymbols[name] ?? "folder"
        }
    }

    private static let categorySymbols: [String: String] = [
        "Grand Pianos": "pianokeys",
        "Uprights & Vintage": "music.note.house",
        "Felt & Creative": "sparkles",
        "Early Keyboards": "building.columns",
        "Electric Pianos": "bolt.fill",
        "Tonewheel Organs": "slider.vertical.3",
        "Combo & Pipe Organs": "chart.bar.fill",
        "Synthesizers": "waveform",
        "Poly Synths": "square.stack.3d.up",
        "Bass & Leads": "music.quarternote.3",
        "Arps & Motion": "repeat",
        "Mallets & Plucked": "tuningfork",
        "Guitars": "guitars",
        "Basses": "guitars.fill",
        "Drums": "metronome",
        "Reed Synths": "wind",
        "World": "globe.asia.australia",
        "Particles": "sparkle",
        "Layers & Splits": "square.3.layers.3d",
        "Style Sets": "music.note.list",
        "Studio Tools": "wrench.and.screwdriver",
    ]

    /// True if the list for this section should be grouped under category headers.
    var showsCategoryHeaders: Bool { self == .all || self == .favorites }
}

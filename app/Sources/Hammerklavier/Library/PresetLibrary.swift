import Observation

/// The preset library: every factory and user preset as `LibraryItem`s, plus
/// the user's favourites and recently used presets (persisted in
/// `Library.json`).
///
/// Item order is the engine's preset order (whose categories are contiguous
/// and already in display order), followed by user presets alphabetically.
/// That single order drives the sidebar, the list, and ⌘[ / ⌘] stepping.
@MainActor
@Observable
final class PresetLibrary {
    /// How many recently used presets are remembered.
    static let recentLimit = 12

    private(set) var items: [LibraryItem] = []
    /// Engine categories in display order (user presets not included).
    private(set) var categories: [String] = []
    private(set) var favorites: Set<PresetReference> = []
    /// Most recent first; may contain references that no longer resolve.
    private(set) var recents: [PresetReference] = []

    /// Persisted favourites in the order they were added, including entries
    /// that do not currently resolve (kept so a temporarily missing preset,
    /// e.g. a renamed user file restored later, keeps its star).
    @ObservationIgnored private var favoriteList: [PresetReference] = []
    @ObservationIgnored private var lookup: [PresetReference: Int] = [:]
    @ObservationIgnored private let store: PresetStore

    init(store: PresetStore) {
        self.store = store
        let state = store.loadLibrary()
        favoriteList = Self.unique(state.favorites)
        favorites = Set(favoriteList)
        recents = Array(Self.unique(state.recents).prefix(Self.recentLimit))
    }

    /// Rebuilds the item list after the factory or user presets changed.
    func rebuild(factory: [FactoryPreset], user: [UserPreset]) {
        var list = factory.map(LibraryItem.init(factory:))
        list += user.map(LibraryItem.init(user:))
        // Identity is kind + name; keep the first of any duplicate so list
        // identifiers stay unique.
        var seen: [PresetReference: Int] = [:]
        list = list.filter { item in
            guard seen[item.reference] == nil else { return false }
            seen[item.reference] = seen.count
            return true
        }
        items = list
        lookup = Dictionary(uniqueKeysWithValues: list.enumerated().map { ($1.reference, $0) })
        var order: [String] = []
        for preset in factory where !order.contains(preset.category) { order.append(preset.category) }
        categories = order
    }

    func item(for reference: PresetReference?) -> LibraryItem? {
        guard let reference, let index = lookup[reference] else { return nil }
        return items[index]
    }

    /// Position of a preset in library order (for ⌘[ / ⌘] stepping).
    func position(of reference: PresetReference?) -> Int? {
        reference.flatMap { lookup[$0] }
    }

    // MARK: Sections

    /// Sidebar entries in display order.
    var sections: [LibrarySection] {
        [.all, .favorites, .recent] + categories.map(LibrarySection.category) + [.user]
    }

    /// Items of a sidebar section that pass the instrument filter and search
    /// words, in the section's natural order (recency for `.recent`).
    func items(in section: LibrarySection, instrument: Instrument?, words: [String]) -> [LibraryItem] {
        let base: [LibraryItem]
        switch section {
        case .all: base = items
        case .favorites: base = items.filter { favorites.contains($0.reference) }
        case .recent: base = recents.compactMap { item(for: $0) }
        case .category(let name): base = items.filter { !$0.isUser && $0.category == name }
        case .user: base = items.filter(\.isUser)
        }
        return base.filter { item in
            (instrument == nil || item.instrument == instrument)
                && LibrarySearch.matches(item.searchKey, words: words)
        }
    }

    // MARK: Favourites & recents

    func isFavorite(_ reference: PresetReference) -> Bool {
        favorites.contains(reference)
    }

    func toggleFavorite(_ reference: PresetReference) {
        if favorites.contains(reference) {
            favorites.remove(reference)
            favoriteList.removeAll { $0 == reference }
        } else {
            favorites.insert(reference)
            favoriteList.append(reference)
        }
        save()
    }

    /// Moves `reference` to the front of the recents, keeping at most `recentLimit`.
    func recordRecent(_ reference: PresetReference) {
        guard recents.first != reference else { return }
        var list = recents.filter { $0 != reference }
        list.insert(reference, at: 0)
        recents = Array(list.prefix(Self.recentLimit))
        save()
    }

    /// Follows a user preset rename in favourites and recents.
    func rename(_ old: PresetReference, to new: PresetReference) {
        favoriteList = Self.unique(favoriteList.map { $0 == old ? new : $0 })
        favorites = Set(favoriteList)
        recents = Self.unique(recents.map { $0 == old ? new : $0 })
        save()
    }

    /// Forgets a deleted user preset.
    func forget(_ reference: PresetReference) {
        favoriteList.removeAll { $0 == reference }
        favorites.remove(reference)
        recents.removeAll { $0 == reference }
        save()
    }

    private func save() {
        store.saveLibrary(LibraryState(favorites: favoriteList, recents: recents))
    }

    /// Removes duplicates, keeping the first occurrence.
    private static func unique(_ list: [PresetReference]) -> [PresetReference] {
        var seen = Set<PresetReference>()
        return list.filter { seen.insert($0).inserted }
    }
}

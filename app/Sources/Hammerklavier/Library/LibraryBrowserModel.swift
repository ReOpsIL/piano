import AppKit
import Observation
import SwiftUI

/// One titled block of the library list (a category under "All", or the
/// whole list of a single section, which has no title).
struct LibraryListSection: Identifiable {
    let title: String?
    let items: [LibraryItem]
    var id: String { title ?? "" }
}

/// State and behaviour of the library browser overlay: open/closed, search
/// text, instrument filter, sidebar section and list selection.
///
/// ## Audition model
/// Moving the selection with ↑/↓ (or clicking a row) loads that preset
/// immediately, so you compare sounds by playing while you browse. Typing in
/// the search field only *selects* the best match (loading at every keystroke
/// would rebuild models for presets you are not interested in); Return loads
/// the selection and closes, Esc closes and keeps whatever is loaded. Presets
/// auditioned along the way are not added to "Recent" — only the one you end
/// up with when the library closes.
@MainActor
@Observable
final class LibraryBrowserModel {
    private(set) var isOpen = false
    /// Search text (bound to the search field).
    var query = "" {
        didSet {
            guard query != oldValue else { return }
            // A search looks through the whole library: starting one inside a category
            // would otherwise answer "nothing matches" for a sound in the next one.
            if oldValue.isEmpty, !query.isEmpty, case .category = section { section = .all }
            selectFirstIfHidden()
        }
    }
    /// nil shows every instrument.
    var instrumentFilter: Instrument? {
        didSet { if instrumentFilter != oldValue { selectFirstIfHidden() } }
    }
    var section: LibrarySection = .all {
        didSet { if section != oldValue { selectFirstIfHidden() } }
    }
    private(set) var selection: PresetReference?
    /// Bumped to ask the search field to take keyboard focus.
    private(set) var searchFocusRequest = 0

    /// Installed by the search field: focuses it synchronously with the caret
    /// at the end (used to redirect a keystroke into it).
    @ObservationIgnored var focusSearchField: (() -> Void)?

    @ObservationIgnored private weak var controller: EngineController?
    @ObservationIgnored private var keyMonitor: LibraryKeyMonitor?
    @ObservationIgnored private var auditionTask: Task<Void, Never>?

    /// Spring used for opening/closing the panel.
    static let animation = Animation.spring(response: 0.38, dampingFraction: 0.86)
    /// While an arrow key auto-repeats, loading waits for this pause so
    /// scrolling quickly past presets does not trigger a model rebuild for each.
    private static let repeatAuditionDelay: Duration = .milliseconds(140)

    func attach(_ controller: EngineController) {
        self.controller = controller
    }

    private var library: PresetLibrary? { controller?.library }

    // MARK: Derived lists

    var words: [String] { LibrarySearch.words(in: query) }

    /// Items currently listed, in display order (flattened sections).
    var visibleItems: [LibraryItem] {
        library?.items(in: section, instrument: instrumentFilter, words: words) ?? []
    }

    /// The list, grouped by category for sections that show category headers.
    var listSections: [LibraryListSection] {
        let items = visibleItems
        guard section.showsCategoryHeaders, let library else {
            return items.isEmpty ? [] : [LibraryListSection(title: nil, items: items)]
        }
        let order = library.categories + [LibraryItem.userCategory]
        let grouped = Dictionary(grouping: items, by: \.category)
        return order.compactMap { name in
            grouped[name].map { LibraryListSection(title: name, items: $0) }
        }
    }

    /// Number of items a sidebar section would list with the current filter and search.
    func count(for section: LibrarySection) -> Int {
        library?.items(in: section, instrument: instrumentFilter, words: words).count ?? 0
    }

    var selectedItem: LibraryItem? { library?.item(for: selection) }

    // MARK: Open / close

    func toggle() {
        isOpen ? close() : open()
    }

    func open() {
        guard !isOpen, let controller else { return }
        let loaded = controller.loadedPreset
        query = ""
        // Open where you are: keep the section (and filter) if they show the
        // loaded preset, otherwise jump to the loaded preset's category.
        if let item = controller.library.item(for: loaded) {
            if let filter = instrumentFilter, filter != item.instrument { instrumentFilter = nil }
            if !visibleItems.contains(where: { $0.reference == item.reference }) {
                section = item.isUser ? .user : .category(item.category)
            }
        }
        selection = loaded
        selectFirstIfHidden()

        controller.computerKeyboard.isSuspended = true
        let window = NSApp.keyWindow ?? NSApp.mainWindow ?? NSApp.windows.first { $0.isVisible }
        let monitor = LibraryKeyMonitor(window: window, hasQuery: { [weak self] in
            !(self?.query.isEmpty ?? true)
        }, perform: { [weak self] command in
            self?.perform(command)
        })
        monitor.install()
        keyMonitor = monitor

        withAnimation(Self.animation) { isOpen = true }
    }

    /// Closes the library, keeping whatever is loaded.
    func close() {
        guard isOpen else { return }
        // Esc keeps what is loaded: drop an audition still waiting to load.
        auditionTask?.cancel()
        auditionTask = nil
        keyMonitor?.remove()
        keyMonitor = nil
        // Drop the search field's focus now, not when the closing animation
        // ends, so the computer keyboard (which ignores keys while text is
        // being edited) plays again immediately.
        if let window = NSApp.keyWindow, window.firstResponder is NSTextView {
            window.makeFirstResponder(nil)
        }
        controller?.computerKeyboard.isSuspended = false
        if let controller, let loaded = controller.loadedPreset {
            controller.library.recordRecent(loaded)
        }
        withAnimation(Self.animation) { isOpen = false }
    }

    /// Return: load the selection (if it is not already loaded) and close.
    func commit() {
        if let item = selectedItem, item.reference != controller?.loadedPreset || auditionTask != nil {
            auditionTask?.cancel()
            auditionTask = nil
            controller?.load(item, recordsRecent: false)
        }
        close()
    }

    // MARK: Selection

    /// Selects (and by default auditions) a row: a single click.
    func select(_ item: LibraryItem, load: Bool = true) {
        selection = item.reference
        if load { audition(item, debounced: false) }
    }

    /// Double-click: load and close.
    func activate(_ item: LibraryItem) {
        selection = item.reference
        commit()
    }

    /// ↑/↓: moves through the visible list and auditions the new row.
    func moveSelection(by offset: Int, isRepeat: Bool = false) {
        let items = visibleItems
        guard !items.isEmpty else { return }
        let target: Int
        if let current = items.firstIndex(where: { $0.reference == selection }) {
            target = (current + offset).clamped(to: 0...(items.count - 1))
            guard target != current else { return }
        } else {
            target = offset >= 0 ? 0 : items.count - 1
        }
        selection = items[target].reference
        audition(items[target], debounced: isRepeat)
    }

    /// ←/→: previous/next sidebar section.
    func moveSection(by offset: Int) {
        guard let sections = library?.sections, !sections.isEmpty else { return }
        let current = sections.firstIndex(of: section) ?? 0
        section = sections[(current + offset).clamped(to: 0...(sections.count - 1))]
    }

    /// Mirrors a preset loaded from elsewhere (⌘[ / ⌘], MIDI program change)
    /// into the selection while the library is open.
    func followLoadedPreset(_ reference: PresetReference?) {
        guard isOpen, let reference, auditionTask == nil, selection != reference else { return }
        selection = reference
    }

    /// Follows a renamed preset.
    func replaceSelection(_ old: PresetReference, with new: PresetReference) {
        if selection == old { selection = new }
    }

    /// Re-selects a listed row after the selected preset disappeared (deleted).
    func revalidateSelection() {
        selectFirstIfHidden()
    }

    func requestSearchFocus() {
        searchFocusRequest &+= 1
    }

    /// Keeps the selection on a listed row: if the filter or search hid the
    /// selected preset, select the first match instead (without loading it).
    private func selectFirstIfHidden() {
        let items = visibleItems
        if !items.contains(where: { $0.reference == selection }) {
            selection = items.first?.reference
        }
    }

    // MARK: Loading

    private func audition(_ item: LibraryItem, debounced: Bool) {
        auditionTask?.cancel()
        auditionTask = nil
        // Re-selecting the preset that is already loaded keeps any edits.
        guard item.reference != controller?.loadedPreset else {
            controller?.previewSound(item)
            return
        }
        guard debounced else {
            controller?.load(item, recordsRecent: false)
            controller?.previewSound(item)
            return
        }
        auditionTask = Task { @MainActor [weak self] in
            try? await Task.sleep(for: Self.repeatAuditionDelay)
            guard !Task.isCancelled, let self else { return }
            self.auditionTask = nil
            self.controller?.load(item, recordsRecent: false)
            self.controller?.previewSound(item)
        }
    }

    private func perform(_ command: LibraryKeyMonitor.Command) {
        switch command {
        case .moveSelection(let offset, let isRepeat): moveSelection(by: offset, isRepeat: isRepeat)
        case .moveSection(let offset): moveSection(by: offset)
        case .commit: commit()
        case .cancel: close()
        case .focusSearch: requestSearchFocus()
        case .focusSearchForTyping: focusSearchField?()
        }
    }
}

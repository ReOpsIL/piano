import AppKit
import SwiftUI

/// The preset list: category sections under "All" and "Favorites", a flat
/// list elsewhere (Recent keeps recency order). Rows are lazily built, and the
/// selection is kept scrolled into view as ↑/↓ move it.
struct LibraryList: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let browser = controller.browser
        let sections = browser.listSections
        ScrollViewReader { proxy in
            ScrollView(.vertical) {
                LazyVStack(alignment: .leading, spacing: 2) {
                    ForEach(sections) { section in
                        if let title = section.title {
                            SectionHeader(title: title, count: section.items.count)
                        }
                        ForEach(section.items) { item in
                            LibraryRow(item: item,
                                       isSelected: browser.selection == item.reference,
                                       isLoaded: controller.loadedPreset == item.reference,
                                       isModified: controller.isModified,
                                       isFavorite: controller.library.isFavorite(item.reference))
                                .id(item.reference)
                                .onTapGesture { click(item) }
                                .accessibilityAction { click(item) }
                        }
                    }
                }
                .padding(.horizontal, 12)
                .padding(.vertical, 10)
            }
            .scrollIndicators(.automatic)
            .overlay {
                if sections.isEmpty { emptyState }
            }
            .onAppear {
                if let selection = browser.selection { proxy.scrollTo(selection, anchor: .center) }
            }
            .onChange(of: browser.selection) { _, selection in
                guard let selection else { return }
                withAnimation(.easeOut(duration: 0.18)) { proxy.scrollTo(selection) }
            }
            .onChange(of: browser.section) {
                if let selection = browser.selection { proxy.scrollTo(selection, anchor: .center) }
            }
        }
    }

    /// Single click selects and auditions; double click loads and closes.
    /// The click count comes from the AppKit event, so the single click acts
    /// immediately instead of waiting out the double-click interval.
    private func click(_ item: LibraryItem) {
        if (NSApp.currentEvent?.clickCount ?? 1) >= 2 {
            controller.browser.activate(item)
        } else {
            controller.browser.select(item)
        }
    }

    private var emptyState: some View {
        let browser = controller.browser
        return VStack(spacing: 10) {
            Image(systemName: browser.section == .favorites ? "star" : "magnifyingglass")
                .font(.system(size: 26, weight: .light))
                .foregroundStyle(Palette.textTertiary)
            Text(emptyMessage)
                .font(.system(size: 12))
                .foregroundStyle(Palette.textSecondary)
                .multilineTextAlignment(.center)
            if browser.section != .all, !browser.query.isEmpty || browser.instrumentFilter != nil {
                let total = browser.count(for: .all)
                if total > 0 {
                    Button("Show \(total) match\(total == 1 ? "" : "es") in All Presets") {
                        browser.section = .all
                    }
                    .buttonStyle(.plain)
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(Palette.accent)
                    .focusEffectDisabled()
                }
            }
        }
        .frame(maxWidth: 320)
    }

    private var emptyMessage: String {
        let browser = controller.browser
        if !browser.query.isEmpty { return "Nothing matches “\(browser.query)”." }
        switch browser.section {
        case .favorites: return "No favorites yet.\nClick the star on any preset to keep it here."
        case .recent: return "Presets you play will appear here."
        case .user: return "No presets of your own yet.\nUse “Save Current As…” below."
        default: return "No presets for this instrument here."
        }
    }
}

/// Category header inside the list.
private struct SectionHeader: View {
    let title: String
    let count: Int

    var body: some View {
        HStack(spacing: 8) {
            Image(systemName: title == LibraryItem.userCategory ? LibrarySection.user.symbol
                  : LibrarySection.category(title).symbol)
                .font(.system(size: 9, weight: .bold))
                .foregroundStyle(Palette.accent.opacity(0.7))
            Text(title.lowercased())
                .groupLabelStyle()
            Rectangle().fill(Palette.hairline).frame(height: 1)
            Text("\(count)")
                .font(.system(size: 9.5, weight: .medium, design: .rounded).monospacedDigit())
                .foregroundStyle(Palette.textTertiary)
        }
        .padding(.horizontal, 8)
        .padding(.top, 12)
        .padding(.bottom, 4)
    }
}

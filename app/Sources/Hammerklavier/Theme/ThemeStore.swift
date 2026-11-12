import AppKit
import SwiftUI

/// The theme the player chose, remembered between launches.
@MainActor
@Observable
final class ThemeStore {
    private static let key = "theme"

    private(set) var theme: Theme

    init() {
        let id = DebugLaunchOptions.theme ?? UserDefaults.standard.string(forKey: Self.key) ?? ""
        theme = Theme.named(id) ?? .graphite
        Theme.current = theme
    }

    func select(_ id: String) {
        guard let chosen = Theme.named(id), chosen != theme else { return }
        Theme.current = chosen
        theme = chosen
        UserDefaults.standard.set(id, forKey: Self.key)
        applyToWindows()
    }

    /// The window's appearance (title bar, menus, scroll bars and text fields follow it) and the
    /// colour behind its views.
    func applyToWindows() {
        for window in NSApp.windows {
            window.appearance = NSAppearance(named: theme.isDark ? .darkAqua : .aqua)
            window.backgroundColor = theme.windowColor
        }
    }
}

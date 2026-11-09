import AppKit
import SwiftUI

/// One look for the whole instrument: the colours `Palette` hands out.
///
/// Each theme keeps the same idea: a quiet body and one saturated accent that behaves like light,
/// so anything in the accent reads as "active / sounding". Dark themes are lit panels in a dark
/// room; light ones are for daylight and for readers who find light text on black hard going.
///
/// The physical things drawn on the panel (ivory and ebony keys, knob caps, drawbar handles, the
/// felt) keep their own colours in every theme, as real hardware would.
struct Theme: Identifiable, Equatable, Sendable {
    let id: String
    let name: String
    let isDark: Bool

    // Body
    let backgroundTop: Color
    let backgroundBottom: Color
    let surfaceTop: Color
    let surfaceBottom: Color
    let well: Color
    /// The colour of faint overlays, borders and grid lines: white on a dark body, black on a light one.
    let ink: Color
    /// How dark shadows are, against a dark theme's.
    let shadowStrength: Double

    // Text
    let textPrimary: Color
    let textSecondary: Color
    let textTertiary: Color

    // Accent
    let accent: Color
    let accentHot: Color
    let accentDeep: Color

    // Status
    let warning: Color
    let clip: Color
    let led: Color

    /// The window's own background, behind the gradient (seen as the window opens or resizes).
    var windowColor: NSColor { NSColor(backgroundBottom) }
}

extension Theme {
    private static func rgb(_ r: Double, _ g: Double, _ b: Double) -> Color { Color(red: r, green: g, blue: b) }

    // MARK: Dark

    /// The original: deep graphite with a warm bias, and amber.
    static let graphite = Theme(
        id: "graphite", name: "Graphite", isDark: true,
        backgroundTop: rgb(0.085, 0.083, 0.090), backgroundBottom: rgb(0.035, 0.034, 0.038),
        surfaceTop: rgb(0.120, 0.117, 0.126), surfaceBottom: rgb(0.078, 0.076, 0.083),
        well: rgb(0.045, 0.044, 0.049), ink: .white, shadowStrength: 1,
        textPrimary: rgb(0.93, 0.91, 0.87), textSecondary: rgb(0.58, 0.56, 0.52), textTertiary: rgb(0.50, 0.49, 0.46),
        accent: rgb(0.910, 0.659, 0.290), accentHot: rgb(1.000, 0.820, 0.520), accentDeep: rgb(0.690, 0.400, 0.140),
        warning: rgb(0.96, 0.55, 0.25), clip: rgb(0.95, 0.28, 0.22), led: rgb(0.45, 0.95, 0.62))

    /// Night blue, with a pale gold.
    static let midnight = Theme(
        id: "midnight", name: "Midnight", isDark: true,
        backgroundTop: rgb(0.070, 0.085, 0.125), backgroundBottom: rgb(0.025, 0.032, 0.055),
        surfaceTop: rgb(0.105, 0.125, 0.175), surfaceBottom: rgb(0.068, 0.082, 0.120),
        well: rgb(0.035, 0.042, 0.068), ink: .white, shadowStrength: 1,
        textPrimary: rgb(0.90, 0.92, 0.96), textSecondary: rgb(0.58, 0.62, 0.70), textTertiary: rgb(0.50, 0.54, 0.62),
        accent: rgb(0.95, 0.76, 0.36), accentHot: rgb(1.00, 0.88, 0.60), accentDeep: rgb(0.72, 0.50, 0.18),
        warning: rgb(0.96, 0.55, 0.25), clip: rgb(0.95, 0.30, 0.26), led: rgb(0.45, 0.95, 0.70))

    /// Dark walnut, with copper.
    static let walnut = Theme(
        id: "walnut", name: "Walnut", isDark: true,
        backgroundTop: rgb(0.135, 0.090, 0.065), backgroundBottom: rgb(0.060, 0.038, 0.027),
        surfaceTop: rgb(0.180, 0.125, 0.092), surfaceBottom: rgb(0.122, 0.082, 0.060),
        well: rgb(0.058, 0.038, 0.028), ink: .white, shadowStrength: 1,
        textPrimary: rgb(0.96, 0.91, 0.84), textSecondary: rgb(0.68, 0.59, 0.50), textTertiary: rgb(0.60, 0.51, 0.43),
        accent: rgb(0.93, 0.56, 0.30), accentHot: rgb(1.00, 0.76, 0.52), accentDeep: rgb(0.70, 0.34, 0.15),
        warning: rgb(0.98, 0.62, 0.30), clip: rgb(0.95, 0.30, 0.24), led: rgb(0.55, 0.95, 0.60))

    /// Pure black and brighter text, for a dark stage or a reader who wants the most contrast.
    static let stageBlack = Theme(
        id: "stageBlack", name: "Stage Black", isDark: true,
        backgroundTop: rgb(0.02, 0.02, 0.02), backgroundBottom: .black,
        surfaceTop: rgb(0.085, 0.085, 0.085), surfaceBottom: rgb(0.050, 0.050, 0.050),
        well: .black, ink: .white, shadowStrength: 1,
        textPrimary: .white, textSecondary: rgb(0.80, 0.80, 0.78), textTertiary: rgb(0.68, 0.68, 0.66),
        accent: rgb(1.00, 0.70, 0.25), accentHot: rgb(1.00, 0.86, 0.55), accentDeep: rgb(0.78, 0.45, 0.12),
        warning: rgb(1.00, 0.58, 0.25), clip: rgb(1.00, 0.30, 0.24), led: rgb(0.40, 1.00, 0.60))

    // MARK: Light

    /// Warm cream, with burnt amber.
    static let ivory = Theme(
        id: "ivory", name: "Ivory", isDark: false,
        backgroundTop: rgb(0.945, 0.925, 0.885), backgroundBottom: rgb(0.875, 0.850, 0.805),
        surfaceTop: rgb(0.990, 0.980, 0.960), surfaceBottom: rgb(0.950, 0.935, 0.905),
        well: rgb(0.855, 0.830, 0.785), ink: .black, shadowStrength: 0.35,
        textPrimary: rgb(0.14, 0.12, 0.10), textSecondary: rgb(0.36, 0.33, 0.29), textTertiary: rgb(0.43, 0.40, 0.36),
        accent: rgb(0.80, 0.45, 0.08), accentHot: rgb(0.72, 0.36, 0.02), accentDeep: rgb(0.62, 0.32, 0.08),
        warning: rgb(0.80, 0.38, 0.05), clip: rgb(0.80, 0.15, 0.10), led: rgb(0.10, 0.55, 0.30))

    /// Cool paper grey, with a deep orange.
    static let paper = Theme(
        id: "paper", name: "Paper", isDark: false,
        backgroundTop: rgb(0.925, 0.930, 0.940), backgroundBottom: rgb(0.850, 0.858, 0.872),
        surfaceTop: rgb(0.985, 0.988, 0.992), surfaceBottom: rgb(0.940, 0.945, 0.955),
        well: rgb(0.835, 0.842, 0.858), ink: .black, shadowStrength: 0.35,
        textPrimary: rgb(0.10, 0.11, 0.13), textSecondary: rgb(0.33, 0.35, 0.39), textTertiary: rgb(0.41, 0.43, 0.47),
        accent: rgb(0.85, 0.40, 0.12), accentHot: rgb(0.76, 0.30, 0.04), accentDeep: rgb(0.62, 0.28, 0.08),
        warning: rgb(0.82, 0.38, 0.06), clip: rgb(0.80, 0.15, 0.12), led: rgb(0.08, 0.52, 0.32))

    /// White and black, for a bright room or a reader who wants the most contrast.
    static let daylight = Theme(
        id: "daylight", name: "Daylight", isDark: false,
        backgroundTop: .white, backgroundBottom: rgb(0.93, 0.93, 0.93),
        surfaceTop: .white, surfaceBottom: rgb(0.975, 0.975, 0.975),
        well: rgb(0.88, 0.88, 0.88), ink: .black, shadowStrength: 0.45,
        textPrimary: .black, textSecondary: rgb(0.22, 0.22, 0.22), textTertiary: rgb(0.32, 0.32, 0.32),
        accent: rgb(0.78, 0.38, 0.00), accentHot: rgb(0.66, 0.30, 0.00), accentDeep: rgb(0.58, 0.28, 0.04),
        warning: rgb(0.75, 0.33, 0.00), clip: rgb(0.75, 0.10, 0.08), led: rgb(0.00, 0.48, 0.24))

    static let all: [Theme] = [graphite, midnight, walnut, stageBlack, ivory, paper, daylight]

    static func named(_ id: String) -> Theme? { all.first { $0.id == id } }

    /// The theme everything draws with. Set only on the main thread, by `ThemeStore`, which then
    /// rebuilds the window's views so each reads the new colours.
    nonisolated(unsafe) static var current: Theme = .graphite
}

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

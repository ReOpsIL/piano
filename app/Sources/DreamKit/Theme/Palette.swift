import SwiftUI

/// The colour system of the instrument, from the theme chosen (see `Theme`).
///
/// Everything is derived from two ideas: a quiet body (graphite, by default, with a slight warm
/// bias so it never looks cold next to the accent) and a single warm accent that behaves like
/// light: it is the only saturated colour, so anything in it reads as "active / sounding".
package enum Palette {
    private static var theme: Theme { Theme.current }

    // MARK: Body

    /// Window background, top of the vertical gradient.
    package static var backgroundTop: Color { theme.backgroundTop }
    /// Window background, bottom of the vertical gradient.
    package static var backgroundBottom: Color { theme.backgroundBottom }
    /// Raised surface (cards, header controls), top edge.
    package static var surfaceTop: Color { theme.surfaceTop }
    /// Raised surface, bottom edge.
    package static var surfaceBottom: Color { theme.surfaceBottom }
    /// Recessed wells (knob tracks, meter troughs, visualiser background).
    package static var well: Color { theme.well }
    /// Faint overlays, borders and grid lines: white on a dark theme, black on a light one. Use it
    /// with a small opacity, as `Palette.ink.opacity(0.05)`.
    package static var ink: Color { theme.ink }
    /// Hairline borders on raised surfaces.
    package static var hairline: Color { theme.ink.opacity(theme.isDark ? 0.07 : 0.10) }
    /// Highlight along the top edge of raised surfaces (fake rim light).
    package static var rimLight: Color { Color.white.opacity(theme.isDark ? 0.10 : 0.85) }
    /// True on a dark theme.
    package static var isDark: Bool { theme.isDark }

    /// A shadow of this darkness on a dark theme, lighter on a light one.
    package static func shadow(_ opacity: Double) -> Color { .black.opacity(opacity * theme.shadowStrength) }

    // MARK: Text

    package static var textPrimary: Color { theme.textPrimary }
    package static var textSecondary: Color { theme.textSecondary }
    /// The faintest text, for captions, tags and hints. About 4.6 : 1 on the background, so
    /// small captions stay readable from the playing position.
    package static var textTertiary: Color { theme.textTertiary }

    // MARK: Accent

    /// The signature accent (#E8A84A, amber, in Graphite).
    package static var accent: Color { theme.accent }
    /// The accent at its most intense: the brightest part of gradients, LEDs and lit text.
    package static var accentHot: Color { theme.accentHot }
    /// Darker, burnt accent for the dim end of gradients.
    package static var accentDeep: Color { theme.accentDeep }

    /// Gradient used for value arcs, meters and the spectrum line.
    package static var accentGradient: LinearGradient {
        LinearGradient(colors: [accentDeep, accent, accentHot], startPoint: .leading, endPoint: .trailing)
    }

    // MARK: Status

    /// Meter colour above -6 dBFS.
    package static var warning: Color { theme.warning }
    /// Meter colour at/over full scale.
    package static var clip: Color { theme.clip }
    /// MIDI activity LED, and anything switched on that is not sounding.
    package static var led: Color { theme.led }

    // MARK: Keyboard (the same in every theme: the keys are real things)

    /// The band's chord on the keys: cool, so it never reads as the amber of a sounding key.
    package static let chordRoot = Color(red: 0.25, green: 0.62, blue: 1.00)
    package static let chordTone = Color(red: 0.45, green: 0.78, blue: 1.00)
    package static let scaleTone = Color(red: 0.55, green: 0.70, blue: 0.85)
    /// A sounding key's glow on the ivory: the deep amber, whatever the theme's accent.
    package static let keyGlow = Color(red: 0.690, green: 0.400, blue: 0.140)

    package static let ivoryTop = Color(red: 0.975, green: 0.955, blue: 0.915)
    package static let ivoryBottom = Color(red: 0.885, green: 0.855, blue: 0.800)
    package static let ivoryPressedTop = Color(red: 0.880, green: 0.850, blue: 0.795)
    package static let ivoryLip = Color(red: 0.760, green: 0.730, blue: 0.680)
    package static let ebonyTop = Color(red: 0.180, green: 0.176, blue: 0.188)
    package static let ebonyBottom = Color(red: 0.040, green: 0.039, blue: 0.044)
    /// The felt key slip above the keys.
    package static let felt = Color(red: 0.180, green: 0.060, blue: 0.055)
}

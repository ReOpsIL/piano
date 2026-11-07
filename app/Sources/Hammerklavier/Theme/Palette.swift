import SwiftUI

/// The colour system of the instrument.
///
/// Everything is derived from two ideas: a deep graphite body (near-black with a
/// slight warm bias so it never looks blue/cold next to the amber) and a single
/// warm amber accent that behaves like light — it is the only saturated colour,
/// so anything amber reads as "active / sounding".
enum Palette {
    // MARK: Body

    /// Window background, top of the vertical gradient.
    static let backgroundTop = Color(red: 0.085, green: 0.083, blue: 0.090)
    /// Window background, bottom of the vertical gradient.
    static let backgroundBottom = Color(red: 0.035, green: 0.034, blue: 0.038)
    /// Raised surface (cards, header controls), top edge.
    static let surfaceTop = Color(red: 0.120, green: 0.117, blue: 0.126)
    /// Raised surface, bottom edge.
    static let surfaceBottom = Color(red: 0.078, green: 0.076, blue: 0.083)
    /// Recessed wells (knob tracks, meter troughs, visualiser background).
    static let well = Color(red: 0.045, green: 0.044, blue: 0.049)
    /// Hairline borders on raised surfaces.
    static let hairline = Color.white.opacity(0.07)
    /// Highlight along the top edge of raised surfaces (fake rim light).
    static let rimLight = Color.white.opacity(0.10)

    // MARK: Text

    static let textPrimary = Color(red: 0.93, green: 0.91, blue: 0.87)
    static let textSecondary = Color(red: 0.58, green: 0.56, blue: 0.52)
    /// The faintest text, for captions, tags and hints. About 4.6 : 1 on the background, so
    /// small captions stay readable from the playing position.
    static let textTertiary = Color(red: 0.50, green: 0.49, blue: 0.46)

    // MARK: Accent

    /// The signature amber (#E8A84A).
    static let accent = Color(red: 0.910, green: 0.659, blue: 0.290)
    /// Hotter, lighter amber for the brightest part of gradients and LEDs.
    static let accentHot = Color(red: 1.000, green: 0.820, blue: 0.520)
    /// Darker, burnt amber for the dim end of gradients.
    static let accentDeep = Color(red: 0.690, green: 0.400, blue: 0.140)

    /// Gradient used for value arcs, meters and the spectrum line.
    static let accentGradient = LinearGradient(
        colors: [accentDeep, accent, accentHot],
        startPoint: .leading, endPoint: .trailing)

    // MARK: Status

    /// Meter colour above -6 dBFS.
    static let warning = Color(red: 0.96, green: 0.55, blue: 0.25)
    /// Meter colour at/over full scale.
    static let clip = Color(red: 0.95, green: 0.28, blue: 0.22)
    /// MIDI activity LED.
    static let led = Color(red: 0.45, green: 0.95, blue: 0.62)

    // MARK: Keyboard

    /// The band's chord on the keys: cool, so it never reads as the amber of a sounding key.
    static let chordRoot = Color(red: 0.25, green: 0.62, blue: 1.00)
    static let chordTone = Color(red: 0.45, green: 0.78, blue: 1.00)
    static let scaleTone = Color(red: 0.55, green: 0.70, blue: 0.85)

    static let ivoryTop = Color(red: 0.975, green: 0.955, blue: 0.915)
    static let ivoryBottom = Color(red: 0.885, green: 0.855, blue: 0.800)
    static let ivoryPressedTop = Color(red: 0.880, green: 0.850, blue: 0.795)
    static let ivoryLip = Color(red: 0.760, green: 0.730, blue: 0.680)
    static let ebonyTop = Color(red: 0.180, green: 0.176, blue: 0.188)
    static let ebonyBottom = Color(red: 0.040, green: 0.039, blue: 0.044)
    /// The felt key slip above the keys.
    static let felt = Color(red: 0.180, green: 0.060, blue: 0.055)
}

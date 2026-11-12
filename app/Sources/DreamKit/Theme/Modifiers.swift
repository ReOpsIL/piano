import SwiftUI

/// A raised panel: vertical surface gradient, hairline border, a rim light
/// on the top edge and a soft drop shadow — the "machined" look of the cards.
package struct RaisedPanel: ViewModifier {
    package var cornerRadius: CGFloat = 14

    package init(cornerRadius: CGFloat = 14) { self.cornerRadius = cornerRadius }

    package func body(content: Content) -> some View {
        let shape = RoundedRectangle(cornerRadius: cornerRadius, style: .continuous)
        content
            .background {
                shape
                    .fill(LinearGradient(colors: [Palette.surfaceTop, Palette.surfaceBottom],
                                         startPoint: .top, endPoint: .bottom))
                    .overlay {
                        // Rim light: a border that is bright at the top and fades out,
                        // suggesting light falling from above onto a bevelled edge.
                        shape.strokeBorder(
                            LinearGradient(colors: [Palette.rimLight, Palette.hairline, Palette.hairline.opacity(0.4)],
                                           startPoint: .top, endPoint: .bottom),
                            lineWidth: 1)
                    }
                    .shadow(color: Palette.shadow(0.45), radius: 10, y: 6)
            }
    }
}

/// A recessed well: darker fill with an inner shadow along the top edge, used
/// for meter troughs, the visualiser and other "cut into the panel" areas.
package struct RecessedWell: ViewModifier {
    package var cornerRadius: CGFloat = 10

    package init(cornerRadius: CGFloat = 10) { self.cornerRadius = cornerRadius }

    package func body(content: Content) -> some View {
        let shape = RoundedRectangle(cornerRadius: cornerRadius, style: .continuous)
        content
            .background {
                shape
                    .fill(Palette.well.shadow(.inner(color: Palette.shadow(0.85), radius: 4, y: 2)))
                    .overlay { shape.strokeBorder(Palette.ink.opacity(0.045), lineWidth: 1) }
            }
            .clipShape(shape)
    }
}

/// A soft amber bloom: the same content blurred behind itself, giving light-
/// emitting elements (LEDs, value arcs, the spectrum line) a gentle glow.
package struct Glow: ViewModifier {
    package var color: Color = Palette.accent
    package var radius: CGFloat = 6
    package var opacity: Double = 0.8

    package init(color: Color = Palette.accent, radius: CGFloat = 6, opacity: Double = 0.8) {
        self.color = color
        self.radius = radius
        self.opacity = opacity
    }

    package func body(content: Content) -> some View {
        content
            .shadow(color: color.opacity(opacity * 0.6), radius: radius * 0.5)
            .shadow(color: color.opacity(opacity * 0.35), radius: radius)
    }
}

package extension View {
    /// Styles the view as a raised instrument panel.
    package func raisedPanel(cornerRadius: CGFloat = 14) -> some View {
        modifier(RaisedPanel(cornerRadius: cornerRadius))
    }

    /// Styles the view as a recessed well.
    package func recessedWell(cornerRadius: CGFloat = 10) -> some View {
        modifier(RecessedWell(cornerRadius: cornerRadius))
    }

    /// Adds a soft light-emitting glow.
    package func glow(_ color: Color = Palette.accent, radius: CGFloat = 6, opacity: Double = 0.8) -> some View {
        modifier(Glow(color: color, radius: radius, opacity: opacity))
    }

    /// Engraved small-caps group label styling.
    package func groupLabelStyle() -> some View {
        self.font(Typography.groupLabel)
            .tracking(Typography.groupTracking)
            .foregroundStyle(Palette.textSecondary)
    }
}

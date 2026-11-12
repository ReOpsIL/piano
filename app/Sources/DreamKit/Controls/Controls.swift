import SwiftUI

// The app's controls share one set of rules, so a button, a switch, a select box and a field in the
// same row read as one family:
//
// - One height, `Control.height` (26 pt), and `Control.compactHeight` (20 pt) only in the toolbar
//   rows of the header, the transport and the score.
// - One shape, the capsule, set into the panel (a `well` fill with a soft inner shadow).
// - One border, amber, visible at rest (`Control.borderOpacity`) and brighter under the pointer or
//   while switched on or open (`Control.litBorderOpacity`).
// - Controls speak in sentence case (`Typography.control`); small caps are for headings and captions.
// - Amber means "switched on". Green (`Palette.led`) means "running": playing, or MIDI arriving.

/// Sizes and border strengths shared by every control.
package enum Control {
    /// The height of a control in a card or a page row.
    package static let height: CGFloat = 26
    /// The height of a control in a toolbar row: the header, the transport, the score strip.
    package static let compactHeight: CGFloat = 20
    /// Space between a capsule's edge and its text.
    package static let padding: CGFloat = 10
    /// The border at rest: gentle, but clearly an outline on both themes.
    package static let borderOpacity: Double = 0.35
    /// The border under the pointer, or while the control is on or open.
    package static let litBorderOpacity: Double = 0.65
}

/// The capsule every control is drawn in: a recessed fill, a faint lift under the pointer, and the
/// amber border.
package struct ControlCapsule: ViewModifier {
    /// Brighter border and fill: under the pointer, on, or open.
    package var isLit = false
    /// A colour for the border in place of amber, such as green while a Play button plays.
    package var tint: Color?

    package init(isLit: Bool = false, tint: Color? = nil) {
        self.isLit = isLit
        self.tint = tint
    }

    package func body(content: Content) -> some View {
        let border = tint ?? Palette.accent
        content
            .background(Capsule().fill(Palette.well.shadow(.inner(color: Palette.shadow(0.6), radius: 2, y: 1))))
            // Drawn over the content, so they must not take its clicks: lit under the pointer, the
            // fill otherwise caught every click meant for a button inside the capsule (a field's
            // + and −), while a click without the pointer over it went through.
            .overlay(Capsule().fill(Palette.ink.opacity(isLit ? 0.05 : 0)).allowsHitTesting(false))
            .overlay(Capsule().strokeBorder(border.opacity(isLit || tint != nil ? Control.litBorderOpacity : Control.borderOpacity),
                                            lineWidth: 1)
                .allowsHitTesting(false))
            .contentShape(Capsule())
    }
}

package extension View {
    /// Draws the view in the control capsule: see `ControlCapsule`.
    package func controlCapsule(isLit: Bool = false, tint: Color? = nil) -> some View {
        modifier(ControlCapsule(isLit: isLit, tint: tint))
    }
}

// MARK: - Buttons

/// A text button in a capsule: the label in `Typography.control`, lit under the pointer, dimmed
/// while disabled. Labels may set their own colour, as a Play button does while it plays.
package struct CapsuleButtonStyle: ButtonStyle {
    /// The toolbar size (`Control.compactHeight`) instead of the card size.
    package var isCompact = false
    /// Lit as if hovered, for a button whose popover is open or whose function is on.
    package var isLit = false
    /// A border colour in place of amber.
    package var tint: Color?

    package init(isCompact: Bool = false, isLit: Bool = false, tint: Color? = nil) {
        self.isCompact = isCompact
        self.isLit = isLit
        self.tint = tint
    }

    package func makeBody(configuration: Configuration) -> some View {
        CapsuleButtonBody(configuration: configuration, isCompact: isCompact, isLit: isLit, tint: tint)
    }
}

private struct CapsuleButtonBody: View {
    let configuration: ButtonStyleConfiguration
    let isCompact: Bool
    let isLit: Bool
    let tint: Color?

    @Environment(\.isEnabled) private var isEnabled
    @State private var isHovering = false

    var body: some View {
        configuration.label
            .font(Typography.control)
            .foregroundStyle(Palette.textPrimary)
            .lineLimit(1)
            .fixedSize()
            .padding(.horizontal, isCompact ? 9 : 12)
            .frame(height: isCompact ? Control.compactHeight : Control.height)
            .controlCapsule(isLit: isEnabled && (isLit || isHovering || configuration.isPressed), tint: tint)
            .opacity(isEnabled ? (configuration.isPressed ? 0.8 : 1) : 0.45)
            .onHover { isHovering = $0 }
            .animation(.easeOut(duration: 0.12), value: isHovering)
    }
}

package extension ButtonStyle where Self == CapsuleButtonStyle {
    /// A text button in a capsule: see `CapsuleButtonStyle`.
    package static var capsule: CapsuleButtonStyle { CapsuleButtonStyle() }
    /// A text button in a capsule at the toolbar size.
    package static var compactCapsule: CapsuleButtonStyle { CapsuleButtonStyle(isCompact: true) }
}

/// A text button that reads as a link: amber, no frame. For an action inside a sentence or under a
/// list ("Edit chords", "Import Charts…").
package struct LinkButtonStyle: ButtonStyle {
    package init() {}

    package func makeBody(configuration: Configuration) -> some View {
        LinkButtonBody(configuration: configuration)
    }
}

private struct LinkButtonBody: View {
    let configuration: ButtonStyleConfiguration
    @Environment(\.isEnabled) private var isEnabled
    @State private var isHovering = false

    var body: some View {
        configuration.label
            .font(Typography.control)
            .foregroundStyle(isHovering && isEnabled ? Palette.accentHot : Palette.accent)
            .opacity(isEnabled ? (configuration.isPressed ? 0.7 : 1) : 0.45)
            .contentShape(Rectangle())
            .onHover { isHovering = $0 }
    }
}

package extension ButtonStyle where Self == LinkButtonStyle {
    /// A text button that reads as a link: see `LinkButtonStyle`.
    package static var textLink: LinkButtonStyle { LinkButtonStyle() }
}

/// The round close button of a panel or overlay.
package struct CloseButton: View {
    package var help = "Close"
    package let action: () -> Void

    package init(help: String = "Close", action: @escaping () -> Void) {
        self.help = help
        self.action = action
    }

    @State private var isHovering = false

    package var body: some View {
        Button(action: action) {
            Image(systemName: "xmark")
                .font(.system(size: 10, weight: .bold))
                .foregroundStyle(isHovering ? Palette.textPrimary : Palette.textSecondary)
                .frame(width: Control.height, height: Control.height)
                .background(Circle().fill(Palette.ink.opacity(isHovering ? 0.09 : 0.05)))
                .overlay(Circle().strokeBorder(Palette.hairline, lineWidth: 1))
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover { isHovering = $0 }
        .help(help)
        .accessibilityLabel(help)
    }
}

// MARK: - Segmented choice

/// One of a few options, as a row of equal segments in a capsule, the chosen one raised and
/// amber-lettered: the look of the parameter cards' choices, for any value.
package struct SegmentedChoice<Value: Hashable>: View {
    package struct Option {
        package let value: Value
        package let title: String
        package var symbol: String?
        package var help: String?

        package init(_ value: Value, _ title: String, symbol: String? = nil, help: String? = nil) {
            self.value = value
            self.title = title
            self.symbol = symbol
            self.help = help
        }
    }

    package let options: [Option]
    @Binding package var selection: Value
    /// The height of a segment; the capsule is 4 pt taller. 22 makes a control of `Control.height`.
    package var segmentHeight: CGFloat = Control.height - 4

    package init(options: [Option], selection: Binding<Value>, segmentHeight: CGFloat = Control.height - 4) {
        self.options = options
        self._selection = selection
        self.segmentHeight = segmentHeight
    }

    @Namespace private var space

    package var body: some View {
        let width = Self.segmentWidth(for: options)
        HStack(spacing: 0) {
            ForEach(options.indices, id: \.self) { index in
                segment(options[index], width: width)
            }
        }
        .padding(2)
        .background(Capsule().fill(Palette.well.shadow(.inner(color: Palette.shadow(0.8), radius: 2, y: 1))))
        .overlay(Capsule().strokeBorder(Palette.ink.opacity(0.05), lineWidth: 1))
        .animation(.spring(response: 0.28, dampingFraction: 0.82), value: selection)
    }

    private func segment(_ option: Option, width: CGFloat) -> some View {
        let isSelected = option.value == selection
        return Button {
            selection = option.value
        } label: {
            HStack(spacing: 4) {
                if let symbol = option.symbol {
                    Image(systemName: symbol)
                        .font(.system(size: 9, weight: .semibold))
                }
                Text(option.title)
                    .font(.system(size: 10, weight: .semibold, design: .rounded))
                    .lineLimit(1)
                    .fixedSize()
            }
            .foregroundStyle(isSelected ? Palette.accentHot : Palette.textSecondary)
            .frame(width: width, height: segmentHeight)
            .background {
                if isSelected {
                    SegmentThumb()
                        .matchedGeometryEffect(id: "selection", in: space)
                }
            }
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(option.help ?? "")
        .accessibilityLabel(option.title)
        .accessibilityAddTraits(isSelected ? .isSelected : [])
    }

    /// Equal segments wide enough for the longest label (about 6.4 pt a character at 10 pt rounded
    /// semibold, plus padding and any symbol).
    package static func segmentWidth(for options: [Option]) -> CGFloat {
        let longest = options.map { CGFloat($0.title.count) * 6.4 + ($0.symbol == nil ? 0 : 14) }.max() ?? 6.4
        return max(26, longest + 14)
    }
}

/// The raised, amber-edged segment that marks the chosen option.
package struct SegmentThumb: View {
    package init() {}

    package var body: some View {
        Capsule()
            .fill(LinearGradient(colors: [Palette.isDark ? Color(white: 0.2) : Palette.surfaceTop, Palette.surfaceBottom],
                                 startPoint: .top, endPoint: .bottom))
            .overlay(Capsule().strokeBorder(Palette.accent.opacity(0.45), lineWidth: 1))
            .shadow(color: Palette.accent.opacity(0.25), radius: 4)
    }
}

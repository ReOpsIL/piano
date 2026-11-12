import SwiftUI

/// The one look of every select box in the app: anything that opens a list to choose from, whether
/// a menu of values, a library or a set of saved sliders. A control capsule (see `Control`) with a
/// chevron on the right.
package enum SelectBox {
    /// The height of a select box, and of every control that sits in a row with one.
    package static let height: CGFloat = Control.height
}

/// Frames its content as a select box (see `SelectBox`). The content is the value or name shown;
/// the chevron is added here so every select box has the same one.
package struct SelectFrame: ViewModifier {
    /// A fixed width, with the chevron at the far right; nil sizes it to its content.
    package var width: CGFloat?
    /// Lit as if hovered, for a select box whose popover is open.
    package var isOpen = false

    package init(width: CGFloat? = nil, isOpen: Bool = false) {
        self.width = width
        self.isOpen = isOpen
    }

    @State private var isHovering = false

    package func body(content: Content) -> some View {
        let isLit = isOpen || isHovering
        HStack(spacing: 6) {
            content
                .lineLimit(1)
            if width != nil { Spacer(minLength: 0) }
            Image(systemName: "chevron.down")
                .font(.system(size: 8, weight: .bold))
                .foregroundStyle(isLit ? Palette.accent : Palette.textSecondary)
        }
        .padding(.horizontal, Control.padding)
        .frame(width: width, height: Control.height)
        .controlCapsule(isLit: isLit)
        .fixedSize(horizontal: width == nil, vertical: false)
        .onHover { isHovering = $0 }
        .animation(.easeOut(duration: 0.12), value: isLit)
    }
}

package extension View {
    /// Frames the view as a select box: see `SelectBox`.
    package func selectFrame(width: CGFloat? = nil, isOpen: Bool = false) -> some View {
        modifier(SelectFrame(width: width, isOpen: isOpen))
    }
}

import SwiftUI

/// The one look of every select box in the app: anything that opens a list to choose from, whether
/// a menu of values, a library or a set of saved sliders.
///
/// A recessed capsule, the same height as the segmented choices and the band page's controls so a
/// row lines up, with an amber border that is visible at rest and brightens under the pointer or
/// while open, and a chevron on the right. Before this, each page drew its own: some were faint
/// hairlines around a caption, some were bare text, and the heights, borders and chevrons differed.
enum SelectBox {
    /// The height of a select box, and of every control that sits in a row with one.
    static let height: CGFloat = 26
    /// Space between the capsule's edge and its text.
    static let padding: CGFloat = 10
    /// The border at rest: gentle, but clearly an outline on both themes.
    static let borderOpacity: Double = 0.35
    /// The border under the pointer or while the list is open.
    static let litBorderOpacity: Double = 0.65
}

/// Frames its content as a select box (see `SelectBox`). The content is the value or name shown;
/// the chevron is added here so every select box has the same one.
struct SelectFrame: ViewModifier {
    /// A fixed width, with the chevron at the far right; nil sizes it to its content.
    var width: CGFloat?
    /// Lit as if hovered, for a select box whose popover is open.
    var isOpen = false
    /// False for an on/off caption that sits beside select boxes and should match them.
    var showsChevron = true

    @State private var isHovering = false

    func body(content: Content) -> some View {
        let isLit = isOpen || isHovering
        HStack(spacing: 6) {
            content
                .lineLimit(1)
            if width != nil { Spacer(minLength: 0) }
            if showsChevron {
                Image(systemName: "chevron.down")
                    .font(.system(size: 8, weight: .bold))
                    .foregroundStyle(isLit ? Palette.accent : Palette.textSecondary)
            }
        }
        .padding(.horizontal, SelectBox.padding)
        .frame(width: width, height: SelectBox.height)
        .background(Capsule().fill(Palette.well.shadow(.inner(color: Palette.shadow(0.6), radius: 2, y: 1))))
        .overlay(Capsule().fill(Palette.ink.opacity(isLit ? 0.05 : 0)))
        .overlay(Capsule().strokeBorder(Palette.accent.opacity(isLit ? SelectBox.litBorderOpacity : SelectBox.borderOpacity),
                                        lineWidth: 1))
        .contentShape(Capsule())
        .fixedSize(horizontal: width == nil, vertical: false)
        .onHover { isHovering = $0 }
        .animation(.easeOut(duration: 0.12), value: isLit)
    }
}

extension View {
    /// Frames the view as a select box: see `SelectBox`.
    func selectFrame(width: CGFloat? = nil, isOpen: Bool = false, showsChevron: Bool = true) -> some View {
        modifier(SelectFrame(width: width, isOpen: isOpen, showsChevron: showsChevron))
    }
}

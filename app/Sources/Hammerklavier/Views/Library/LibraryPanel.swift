import SwiftUI

/// The library panel: search and instrument filter on top, sections on the
/// left, presets in the middle, actions and details at the bottom.
///
/// All keyboard handling (↑/↓ audition, Return, Esc, ←/→ sections, ⌘F,
/// type-to-search) lives in `LibraryKeyMonitor`, installed by the model while
/// the panel is open — the views here only render model state and handle the
/// mouse.
struct LibraryPanel: View {
    private static let cornerRadius: CGFloat = 18

    var body: some View {
        let shape = RoundedRectangle(cornerRadius: Self.cornerRadius, style: .continuous)
        VStack(spacing: 0) {
            LibraryTopBar()
            hairline
            HStack(spacing: 0) {
                LibrarySidebar()
                    .frame(width: 212)
                Rectangle().fill(Palette.hairline).frame(width: 1)
                LibraryList()
            }
            hairline
            LibraryFooter()
        }
        .background {
            shape.fill(LinearGradient(colors: [Palette.surfaceTop, Palette.backgroundBottom],
                                      startPoint: .top, endPoint: .bottom))
        }
        .clipShape(shape)
        .overlay {
            shape.strokeBorder(
                LinearGradient(colors: [Color.white.opacity(0.16), Palette.hairline, Palette.hairline.opacity(0.4)],
                               startPoint: .top, endPoint: .bottom),
                lineWidth: 1)
        }
        .shadow(color: .black.opacity(0.6), radius: 40, y: 18)
        .shadow(color: Palette.accent.opacity(0.05), radius: 60)
        // Swallow clicks so they don't fall through to the backdrop (which closes).
        .contentShape(shape)
        .onTapGesture {}
        .accessibilityElement(children: .contain)
        .accessibilityLabel("Preset Library")
    }

    private var hairline: some View {
        Rectangle().fill(Palette.hairline).frame(height: 1)
    }
}

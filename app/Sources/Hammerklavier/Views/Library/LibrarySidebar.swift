import SwiftUI

/// The library's left column: All / Favorites / Recent, the engine's
/// categories in engine order, then the user's presets — each with a glyph
/// and a live count (respecting the instrument filter and the search, so the
/// sidebar shows where matches are). ←/→ walk the same list.
struct LibrarySidebar: View {
    @Environment(EngineController.self) private var controller
    @Namespace private var highlight

    var body: some View {
        let library = controller.library
        ScrollView(.vertical, showsIndicators: false) {
            VStack(alignment: .leading, spacing: 2) {
                heading("library")
                row(.all)
                row(.favorites)
                row(.recent)
                heading("categories")
                ForEach(library.categories, id: \.self) { name in
                    row(.category(name))
                }
                heading("yours")
                row(.user)
            }
            .padding(.horizontal, 10)
            .padding(.vertical, 12)
        }
        .background(Palette.shadow(0.12))
        .animation(.spring(response: 0.3, dampingFraction: 0.85), value: controller.browser.section)
    }

    private func heading(_ text: String) -> some View {
        Text(text)
            .font(Typography.caption)
            .tracking(Typography.captionTracking)
            .foregroundStyle(Palette.textTertiary)
            .padding(.leading, 10)
            .padding(.top, 10)
            .padding(.bottom, 3)
    }

    private func row(_ section: LibrarySection) -> some View {
        let browser = controller.browser
        let isSelected = browser.section == section
        let count = browser.count(for: section)
        return Button {
            browser.section = section
        } label: {
            HStack(spacing: 9) {
                Image(systemName: isSelected && section == .favorites ? "star.fill" : section.symbol)
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(isSelected ? Palette.accent : Palette.textSecondary)
                    .frame(width: 18)
                Text(section.title)
                    .font(.system(size: 12, weight: isSelected ? .semibold : .regular))
                    .foregroundStyle(isSelected ? Palette.textPrimary : Palette.textSecondary)
                    .lineLimit(1)
                Spacer(minLength: 4)
                Text("\(count)")
                    .font(.system(size: 10, weight: .medium, design: .rounded).monospacedDigit())
                    .foregroundStyle(count == 0 ? Palette.textTertiary.opacity(0.6)
                                     : (isSelected ? Palette.accent : Palette.textTertiary))
                    .contentTransition(.numericText())
            }
            .padding(.horizontal, 10)
            .frame(height: 28)
            .background {
                if isSelected {
                    RoundedRectangle(cornerRadius: 8, style: .continuous)
                        .fill(Palette.ink.opacity(0.06))
                        .overlay(alignment: .leading) {
                            Capsule()
                                .fill(Palette.accent)
                                .frame(width: 3, height: 14)
                                .glow(radius: 3, opacity: 0.6)
                                .offset(x: -1)
                        }
                        .matchedGeometryEffect(id: "section", in: highlight)
                }
            }
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .accessibilityLabel("\(section.title), \(count) presets")
        .accessibilityAddTraits(isSelected ? .isSelected : [])
    }
}

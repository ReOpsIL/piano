import SwiftUI

/// One preset in the library list: instrument glyph, name and one-line
/// description, tag chips, instrument badge and a favourite star.
///
/// Two highlights that usually coincide while browsing, but mean different
/// things: the *selection* (keyboard cursor) is a lifted row with an amber
/// outline; the *loaded* preset (what you hear) has a lit glyph, an amber
/// name and a "playing" marker.
struct LibraryRow: View {
    let item: LibraryItem
    let isSelected: Bool
    let isLoaded: Bool
    let isModified: Bool
    let isFavorite: Bool

    @Environment(EngineController.self) private var controller
    @State private var isHovering = false

    /// Tags shown inline; the footer shows all of them.
    private static let maxTags = 3

    var body: some View {
        let shape = RoundedRectangle(cornerRadius: 10, style: .continuous)
        HStack(spacing: 12) {
            InstrumentGlyph(instrument: item.instrument, size: 28, isLit: isLoaded)
            VStack(alignment: .leading, spacing: 2) {
                HStack(spacing: 7) {
                    Text(item.name)
                        .font(.system(size: 13, weight: .semibold))
                        .foregroundStyle(isLoaded ? Palette.accentHot : Palette.textPrimary)
                        .lineLimit(1)
                    if isLoaded {
                        PlayingMarker(isModified: isModified)
                    }
                }
                Text(item.description)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textSecondary)
                    .lineLimit(1)
                    .truncationMode(.tail)
            }
            .layoutPriority(1)
            Spacer(minLength: 8)
            HStack(spacing: 4) {
                ForEach(item.tags.prefix(Self.maxTags), id: \.self) { TagChip(text: $0) }
            }
            InstrumentBadge(instrument: item.instrument, isProminent: isLoaded)
            star
        }
        .padding(.leading, 8)
        .padding(.trailing, 6)
        .frame(height: 50)
        .background {
            shape.fill(Palette.ink.opacity(isSelected ? 0.075 : (isHovering ? 0.035 : 0)))
        }
        .overlay {
            shape.strokeBorder(isSelected ? Palette.accent.opacity(0.45) : .clear, lineWidth: 1)
        }
        .contentShape(shape)
        .onHover { isHovering = $0 }
        .animation(.easeOut(duration: 0.12), value: isSelected)
        // One element named for the sound. Combining the children would make the star the
        // row's action, so choosing a sound by accessibility starred it instead; the star is
        // an action of its own.
        .accessibilityElement(children: .ignore)
        .accessibilityLabel(item.name)
        .accessibilityValue([isLoaded ? "Playing" : nil, isFavorite ? "Favorite" : nil].compactMap { $0 }.joined(separator: ", "))
        .accessibilityHint(item.description)
        .accessibilityAddTraits(isSelected ? [.isButton, .isSelected] : .isButton)
        .accessibilityAction(named: isFavorite ? "Remove from Favorites" : "Add to Favorites") {
            controller.library.toggleFavorite(item.reference)
        }
    }

    private var star: some View {
        Button {
            controller.library.toggleFavorite(item.reference)
        } label: {
            Image(systemName: isFavorite ? "star.fill" : "star")
                .font(.system(size: 12, weight: .semibold))
                .foregroundStyle(isFavorite ? Palette.accent : Palette.textTertiary.opacity(isHovering || isSelected ? 1 : 0.45))
                .glow(radius: 3, opacity: isFavorite ? 0.5 : 0)
                .frame(width: 28, height: 28)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .help(isFavorite ? "Remove from Favorites" : "Add to Favorites")
        .accessibilityLabel(isFavorite ? "Remove from Favorites" : "Add to Favorites")
    }
}

/// "Playing" marker next to the loaded preset's name (with the modified dot
/// if the sound has been edited since).
private struct PlayingMarker: View {
    let isModified: Bool

    var body: some View {
        HStack(spacing: 4) {
            Image(systemName: "speaker.wave.2.fill")
                .font(.system(size: 8, weight: .bold))
            Text(isModified ? "edited" : "playing")
                .font(Typography.caption)
                .tracking(Typography.captionTracking)
        }
        .foregroundStyle(Palette.accent.opacity(0.85))
        .fixedSize()
    }
}

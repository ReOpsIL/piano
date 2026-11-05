import SwiftUI

/// The instrument's SF Symbol in a small recessed circle — the visual key used
/// by the header pill and the library rows. Lit (amber) when highlighted.
struct InstrumentGlyph: View {
    let instrument: Instrument
    var size: CGFloat = 24
    var isLit = false

    var body: some View {
        Image(systemName: instrument.symbol)
            .font(.system(size: size * 0.44, weight: .semibold))
            .foregroundStyle(isLit ? Palette.accentHot : Palette.accent.opacity(0.85))
            .frame(width: size, height: size)
            .background(Circle().fill(Palette.well))
            .overlay(Circle().strokeBorder(Color.white.opacity(0.06), lineWidth: 1))
            .glow(radius: 4, opacity: isLit ? 0.6 : 0)
            .accessibilityLabel(instrument.title)
    }
}

/// A compact capsule naming the instrument ("Organ"), used in library rows.
struct InstrumentBadge: View {
    let instrument: Instrument
    var isProminent = false

    var body: some View {
        HStack(spacing: 4) {
            Image(systemName: instrument.symbol)
                .font(.system(size: 8, weight: .bold))
            Text(instrument.title)
                .font(.system(size: 9.5, weight: .semibold))
        }
        .foregroundStyle(isProminent ? Palette.accent : Palette.textSecondary)
        .padding(.horizontal, 7)
        .padding(.vertical, 3)
        .background(Capsule().fill(Color.white.opacity(isProminent ? 0.07 : 0.04)))
        .overlay(Capsule().strokeBorder(isProminent ? Palette.accent.opacity(0.3) : Palette.hairline, lineWidth: 0.5))
        .fixedSize()
    }
}

/// A small tag chip ("warm", "jazz").
struct TagChip: View {
    let text: String

    var body: some View {
        Text(text)
            .font(.system(size: 9.5, weight: .medium))
            .foregroundStyle(Palette.textTertiary)
            .padding(.horizontal, 6)
            .padding(.vertical, 2)
            .background(RoundedRectangle(cornerRadius: 4, style: .continuous).fill(Color.white.opacity(0.035)))
            .overlay(RoundedRectangle(cornerRadius: 4, style: .continuous).strokeBorder(Palette.hairline, lineWidth: 0.5))
            .lineLimit(1)
            .fixedSize()
    }
}

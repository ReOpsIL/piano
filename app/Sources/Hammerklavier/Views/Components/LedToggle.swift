import SwiftUI

/// A switch as a capsule, with a light that is on when it is.
struct LedToggle: View {
    let title: String
    let symbol: String
    let isOn: Bool
    let action: () -> Void

    var body: some View {
        Button(action: action) {
            HStack(spacing: 6) {
                Circle()
                    .fill(isOn ? Palette.led : Palette.textTertiary.opacity(0.35))
                    .frame(width: 6, height: 6)
                    .shadow(color: isOn ? Palette.led.opacity(0.7) : .clear, radius: 3)
                Image(systemName: symbol)
                    .font(.system(size: 10, weight: .semibold))
                Text(title)
                    .font(.system(size: 11, weight: .semibold, design: .rounded))
                    .fixedSize()
            }
            .foregroundStyle(isOn ? Palette.textPrimary : Palette.textSecondary)
            .padding(.horizontal, 11)
            .frame(height: BandCapsule.height)
            .background(Capsule().fill(Palette.well))
            .overlay(Capsule().strokeBorder(isOn ? Palette.led.opacity(0.45) : Palette.accent.opacity(0.2), lineWidth: 1))
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .accessibilityLabel(title)
        .accessibilityValue(isOn ? "On" : "Off")
    }
}

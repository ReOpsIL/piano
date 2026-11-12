import SwiftUI

/// A switch as a capsule, with an amber light that is on when it is (see `Control`).
struct LedToggle: View {
    let title: String
    var symbol: String?
    let isOn: Bool
    /// The toolbar size (`Control.compactHeight`) instead of the card size.
    var isCompact = false
    let action: () -> Void

    @Environment(\.isEnabled) private var isEnabled
    @State private var isHovering = false

    var body: some View {
        Button(action: action) {
            HStack(spacing: 6) {
                LED(isOn: isOn, color: Palette.accent, size: 6)
                if let symbol {
                    Image(systemName: symbol)
                        .font(.system(size: 10, weight: .semibold))
                }
                Text(title)
                    .font(Typography.control)
                    .fixedSize()
            }
            .foregroundStyle(isOn ? Palette.textPrimary : Palette.textSecondary)
            .padding(.horizontal, isCompact ? 9 : 11)
            .frame(height: isCompact ? Control.compactHeight : Control.height)
            .controlCapsule(isLit: isEnabled && (isOn || isHovering))
            .opacity(isEnabled ? 1 : 0.45)
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover { isHovering = $0 }
        .animation(.easeOut(duration: 0.12), value: isHovering)
        .accessibilityLabel(title)
        .accessibilityValue(isOn ? "On" : "Off")
    }
}

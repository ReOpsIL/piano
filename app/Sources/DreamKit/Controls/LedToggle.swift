import SwiftUI

/// A switch as a capsule, with an amber light that is on when it is (see `Control`).
package struct LedToggle: View {
    package let title: String
    package var symbol: String?
    package let isOn: Bool
    /// The toolbar size (`Control.compactHeight`) instead of the card size.
    package var isCompact = false
    package let action: () -> Void

    package init(title: String, symbol: String? = nil, isOn: Bool, isCompact: Bool = false, action: @escaping () -> Void) {
        self.title = title
        self.symbol = symbol
        self.isOn = isOn
        self.isCompact = isCompact
        self.action = action
    }

    @Environment(\.isEnabled) private var isEnabled
    @State private var isHovering = false

    package var body: some View {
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

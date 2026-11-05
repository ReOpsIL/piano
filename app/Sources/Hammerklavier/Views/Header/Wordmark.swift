import SwiftUI

/// The "HAMMERKLAVIER" wordmark: thin, widely letter-spaced, with a subtle
/// warm-white-to-amber gradient as if lit from the left.
struct Wordmark: View {
    var body: some View {
        Text("HAMMERKLAVIER")
            .font(Typography.wordmark)
            .tracking(Typography.wordmarkTracking)
            .foregroundStyle(
                LinearGradient(colors: [Palette.textPrimary, Palette.accentHot.opacity(0.95), Palette.accent],
                               startPoint: .leading, endPoint: .trailing))
            .shadow(color: Palette.accent.opacity(0.25), radius: 8)
            .fixedSize()
            .accessibilityAddTraits(.isHeader)
    }
}

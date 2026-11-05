import SwiftUI

/// A tiny "the model is being rebuilt" indicator: a short amber bar with a
/// highlight sweeping across it. Deliberately small and low-contrast — a
/// rebuild is normal and fast, so it should be noticed, not alarm.
struct RebuildShimmer: View {
    var body: some View {
        TimelineView(.animation(minimumInterval: 1 / 30)) { context in
            let phase = context.date.timeIntervalSinceReferenceDate.truncatingRemainder(dividingBy: 1.1) / 1.1
            Capsule()
                .fill(Palette.accent.opacity(0.18))
                .overlay {
                    GeometryReader { proxy in
                        let width = proxy.size.width
                        LinearGradient(colors: [.clear, Palette.accentHot.opacity(0.9), .clear],
                                       startPoint: .leading, endPoint: .trailing)
                            .frame(width: width * 0.5)
                            .offset(x: -width * 0.5 + width * 1.5 * phase)
                    }
                    .clipShape(Capsule())
                }
                .frame(width: 34, height: 3)
                .glow(radius: 3, opacity: 0.5)
        }
        .help("Rebuilding the physical model…")
        .accessibilityLabel("Rebuilding")
    }
}

import AppKit
import DreamKit
import SwiftUI

/// The player in the menu bar: enough to run Horizon all day without its window. Mock:
/// docs/world-dream-app.md, "The screens", screen 4.
struct MenuBarPlayer: View {
    @Environment(HorizonModel.self) private var model
    @Environment(\.openWindow) private var openWindow

    var body: some View {
        let dream = model.dream
        VStack(alignment: .leading, spacing: 16) {
            VStack(alignment: .leading, spacing: 4) {
                Text("\(model.session.title) · \(dream.mood?.tradition.isEmpty == false ? dream.mood!.tradition : "Dream mood")".uppercased())
                    .font(Typography.caption)
                    .tracking(Typography.captionTracking)
                    .foregroundStyle(Tradition.of(dream.mood).colour)
                Text(dream.mood?.name ?? "Dream")
                    .font(.system(size: 28, weight: .regular, design: .serif))
                    .foregroundStyle(Palette.textPrimary)
                Text(dream.pieceDescription)
                    .font(.system(size: 11))
                    .foregroundStyle(Palette.textSecondary)
                    .lineLimit(2)
            }

            HStack(spacing: 12) {
                PlayButton(dream: dream, size: 44)
                Button { dream.newPiece() } label: {
                    Image(systemName: "forward.end")
                }
                .buttonStyle(.capsule)
                .help("New piece")
                .accessibilityLabel("New piece")
                VStack(alignment: .leading, spacing: 0) {
                    Text(model.clock)
                        .font(.system(size: 22, weight: .medium, design: .rounded).monospacedDigit())
                        .foregroundStyle(Palette.textPrimary)
                    Text(model.clockCaption)
                        .font(.system(size: 10))
                        .foregroundStyle(Palette.textSecondary)
                }
            }

            SessionPicker(isCompact: true)

            Divider().overlay(Palette.hairline)
            Button("Open Horizon") {
                openWindow(id: "main")
                NSApp.activate()
            }
            .buttonStyle(.textLink)
        }
        .padding(18)
        .frame(width: 360)
        .background(Palette.backgroundBottom)
    }
}

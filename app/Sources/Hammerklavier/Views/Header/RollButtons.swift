import SwiftUI

/// The dice beside the preset pill: new settings for the current sound, and a way back.
struct RollButtons: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        HStack(spacing: 4) {
            RoundHeaderButton(symbol: "dice", label: "Roll new settings",
                              help: "Moves many controls of this sound at random, from its saved patch. Save it if you like it.") {
                controller.rollSound()
            }
            if controller.canUndoRoll {
                RoundHeaderButton(symbol: "arrow.uturn.backward", label: "Back to the last settings",
                                  help: "Goes back to the settings from before the last roll.") {
                    controller.undoRoll()
                }
                .transition(.opacity.combined(with: .scale(scale: 0.8)))
            }
        }
        .animation(.easeOut(duration: 0.15), value: controller.canUndoRoll)
    }
}

private struct RoundHeaderButton: View {
    let symbol: String
    let label: String
    let help: String
    let action: () -> Void

    @State private var isHovering = false

    var body: some View {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 14, weight: .medium))
                .foregroundStyle(isHovering ? Palette.accent : Palette.textSecondary)
                .frame(width: 34, height: 34)
                .background(Circle().fill(Palette.well))
                .overlay {
                    Circle().strokeBorder(isHovering ? Palette.accent.opacity(0.35) : Palette.hairline, lineWidth: 1)
                }
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover { isHovering = $0 }
        .help(help)
        .accessibilityLabel(label)
    }
}

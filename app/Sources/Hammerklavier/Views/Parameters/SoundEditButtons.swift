import SwiftUI

/// Undo, redo and A/B for the sound, beside the page tabs: right above the controls they act on.
///
/// A/B shows only once the sound is edited. A is the edits, B the saved patch.
struct SoundEditButtons: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        HStack(spacing: 2) {
            Rectangle()
                .fill(Palette.hairline)
                .frame(width: 1, height: 14)
                .padding(.trailing, 6)
            EditIconButton(symbol: "arrow.uturn.backward", label: controller.undoTitle,
                           help: "\(controller.undoTitle) (⌘Z). Goes back a step: a knob, a macro, or a roll of the dice.",
                           action: controller.undoEdit)
                .disabled(!controller.canUndoEdit)
            EditIconButton(symbol: "arrow.uturn.forward", label: controller.redoTitle,
                           help: "\(controller.redoTitle) (⇧⌘Z)", action: controller.redoEdit)
                .disabled(!controller.canRedoEdit)
            if controller.canCompare {
                CompareButton(isOn: controller.isComparing, action: controller.toggleCompare)
                    .padding(.leading, 4)
                    .transition(.opacity)
            }
        }
        .fixedSize()
        .animation(.easeOut(duration: 0.15), value: controller.canCompare)
    }
}

private struct EditIconButton: View {
    let symbol: String
    let label: String
    let help: String
    let action: () -> Void

    @Environment(\.isEnabled) private var isEnabled
    @State private var isHovering = false

    var body: some View {
        Button(action: action) {
            Image(systemName: symbol)
                .font(.system(size: 11, weight: .semibold))
                .foregroundStyle(isHovering && isEnabled ? Palette.accent : Palette.textSecondary)
                .opacity(isEnabled ? 1 : 0.35)
                .frame(width: 22, height: 18)
                .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover { isHovering = $0 }
        .help(help)
        .accessibilityLabel(label)
    }
}

/// Plays the saved patch in place of the edits while it is lit.
private struct CompareButton: View {
    let isOn: Bool
    let action: () -> Void

    @State private var isHovering = false

    var body: some View {
        Button(action: action) {
            HStack(spacing: 0) {
                Text("A")
                    .foregroundStyle(isOn ? Palette.textTertiary : Palette.accentHot)
                Text("/")
                    .foregroundStyle(Palette.textTertiary)
                Text("B")
                    .foregroundStyle(isOn ? Palette.accentHot : Palette.textTertiary)
            }
            .font(Typography.groupLabel)
            .tracking(0.6)
            .padding(.horizontal, 9)
            .frame(height: 20)
            .background(Capsule().fill(isOn ? Palette.accent.opacity(0.18) : Palette.well))
            .overlay {
                Capsule().strokeBorder(isOn ? Palette.accent.opacity(0.7) : isHovering ? Palette.accent.opacity(0.4) : Palette.hairline,
                                       lineWidth: 1)
            }
            .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover { isHovering = $0 }
        .help(isOn ? "B: the saved patch is playing. Click to go back to your edits, A (⌥⌘B)."
                   : "A: your edits are playing. Click to hear the saved patch, B, and again to come back (⌥⌘B). Changing a control brings your edits back first.")
        .accessibilityLabel("Compare with the saved patch")
        .accessibilityValue(isOn ? "Playing the saved patch" : "Playing your edits")
    }
}

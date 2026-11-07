import SwiftUI

/// The dice beside the preset pill: new settings for the current sound, and a way back.
struct RollButtons: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        HStack(spacing: 4) {
            DiceButton {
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

/// The dice. A roll throws it: it spins, tumbles through its faces, lands on one with a flash
/// of amber, and a moment later is the pair of dice again. With Reduce Motion it only flashes.
private struct DiceButton: View {
    let action: () -> Void

    @Environment(\.accessibilityReduceMotion) private var reduceMotion
    @State private var isHovering = false
    @State private var spin = 0.0
    @State private var bounce = 1.0
    /// The face shown while it tumbles, 1...6, or nil at rest.
    @State private var face: Int?
    @State private var flash = false
    @State private var throwID = 0

    /// Faces shown during the tumble, and how long each one stays.
    private static let tumbleFaces = 7
    private static let faceTime: Duration = .milliseconds(55)

    var body: some View {
        Button {
            action()
            roll()
        } label: {
            Image(systemName: face.map { "die.face.\($0).fill" } ?? "dice")
                .font(.system(size: 14, weight: .medium))
                .foregroundStyle(isHovering || face != nil ? Palette.accent : Palette.textSecondary)
                .contentTransition(.symbolEffect(.replace))
                .rotationEffect(.degrees(spin))
                .scaleEffect(bounce)
                .glow(radius: 8, opacity: flash ? 0.9 : 0)
                .frame(width: 34, height: 34)
                .background(Circle().fill(Palette.well))
                .overlay {
                    Circle().strokeBorder(isHovering || flash ? Palette.accent.opacity(0.45) : Palette.hairline, lineWidth: 1)
                }
                .contentShape(Circle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover { isHovering = $0 }
        .help("Moves many controls of this sound at random, from its saved patch. Save it if you like it.")
        .accessibilityLabel("Roll new settings")
    }

    private func roll() {
        throwID += 1
        let id = throwID
        if reduceMotion {
            withAnimation(.easeOut(duration: 0.15)) { flash = true }
            Task { @MainActor in
                try? await Task.sleep(for: .milliseconds(400))
                guard id == throwID else { return }
                withAnimation(.easeOut(duration: 0.4)) { flash = false }
            }
            return
        }
        // One or two whole turns, either way, so it lands square and each throw looks different.
        let turn = (Bool.random() ? 1.0 : -1.0) * (Bool.random() ? 360.0 : 720.0)
        withAnimation(.spring(response: 0.55, dampingFraction: 0.62)) { spin += turn }
        withAnimation(.spring(response: 0.18, dampingFraction: 0.45)) { bounce = 1.25 }
        Task { @MainActor in
            var last = 0
            for _ in 0..<Self.tumbleFaces {
                var next = Int.random(in: 1...6)
                if next == last { next = next % 6 + 1 }
                last = next
                face = next
                try? await Task.sleep(for: Self.faceTime)
                guard id == throwID else { return }
            }
            withAnimation(.spring(response: 0.3, dampingFraction: 0.5)) { bounce = 1 }
            withAnimation(.easeOut(duration: 0.12)) { flash = true }
            try? await Task.sleep(for: .milliseconds(650))
            guard id == throwID else { return }
            withAnimation(.easeOut(duration: 0.5)) { flash = false }
            face = nil
        }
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

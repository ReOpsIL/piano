import SwiftUI

/// Small legend showing the computer-keyboard octave and velocity and the
/// keys that change them.
struct KeyboardHint: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let keys = controller.computerKeyboard
        // The key legend is the first thing to go when the row runs out of room.
        ViewThatFits(in: .horizontal) {
            HStack(spacing: 14) {
                readouts(keys)
                legend
            }
            .fixedSize()
            readouts(keys)
                .fixedSize()
        }
        .help("Play from the computer keyboard: A–; are white keys, W E T Y U O P black keys. M glides Morph; , and . nudge it.")
    }

    @ViewBuilder
    private func readouts(_ keys: ComputerKeyboard) -> some View {
        HStack(spacing: 14) {
            item(caption: "octave", value: keys.octaveName, hint: "Z X")
            item(caption: "velocity", value: "\(Int((keys.velocity * 100).rounded()))", hint: "C V")
        }
    }

    private var legend: some View {
        HStack(spacing: 4) {
            KeyCap("A")
            Text("…").foregroundStyle(Palette.textTertiary)
            KeyCap(";")
            Text("play").font(Typography.caption).foregroundStyle(Palette.textTertiary)
            KeyCap("space")
            Text("sustain").font(Typography.caption).foregroundStyle(Palette.textTertiary)
            KeyCap("M")
            Text("morph").font(Typography.caption).foregroundStyle(Palette.textTertiary)
        }
    }

    private func item(caption: String, value: String, hint: String) -> some View {
        HStack(spacing: 5) {
            Text(caption).font(Typography.caption).foregroundStyle(Palette.textTertiary)
            Text(value).font(Typography.readout).foregroundStyle(Palette.textPrimary)
            KeyCap(hint)
        }
    }
}

/// A tiny key-cap glyph for keyboard hints.
private struct KeyCap: View {
    let label: String
    init(_ label: String) { self.label = label }

    var body: some View {
        Text(label)
            .font(.system(size: 9, weight: .semibold, design: .rounded))
            .foregroundStyle(Palette.textSecondary)
            .padding(.horizontal, 4)
            .padding(.vertical, 1)
            .background(RoundedRectangle(cornerRadius: 3).fill(Color.white.opacity(0.06)))
            .overlay(RoundedRectangle(cornerRadius: 3).strokeBorder(Color.white.opacity(0.08), lineWidth: 0.5))
    }
}

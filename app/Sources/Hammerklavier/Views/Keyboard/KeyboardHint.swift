import Accordion
import SwiftUI

/// Small legend showing the computer-keyboard octave and velocity and the
/// keys that change them, for the piano keys or the accordion's buttons.
struct KeyboardHint: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let keys = controller.computerKeyboard
        // The key legend is the first thing to go when the row runs out of room.
        ViewThatFits(in: .horizontal) {
            HStack(spacing: 14) {
                readouts(keys)
                legend(keys.accordion)
            }
            .fixedSize()
            readouts(keys)
                .fixedSize()
        }
        .help(help(keys.accordion))
    }

    private func help(_ accordion: AccordionLayout?) -> String {
        guard let accordion else {
            return "Play from the computer keyboard: A–; are white keys, W E T Y U O P black keys. M glides Morph; , and . nudge it."
        }
        var text = "Play the accordion's buttons from the computer keyboard: each button shows its key. "
            + "- and = move the octave, [ and ] the velocity."
        if !accordion.system.isChromatic {
            text += " Hold the space bar to pull the bellows."
        } else if accordion.rows > 3 {
            text += " Row 5 repeats row 2: play it with the mouse."
        }
        return text
    }

    @ViewBuilder
    private func readouts(_ keys: ComputerKeyboard) -> some View {
        HStack(spacing: 14) {
            let accordion = keys.accordion != nil
            item(caption: accordion ? "from" : "octave", value: keys.octaveName, hint: accordion ? "- =" : "Z X")
            item(caption: "velocity", value: "\(Int((keys.velocity * 100).rounded()))", hint: accordion ? "[ ]" : "C V")
        }
    }

    private func legend(_ accordion: AccordionLayout?) -> some View {
        HStack(spacing: 4) {
            KeyCap(accordion.map(Self.playKeys) ?? "A – ;")
            Text("play").font(Typography.caption).foregroundStyle(Palette.textTertiary)
            KeyCap("space")
            Text(accordion?.system.isChromatic == false ? "bellows" : "sustain")
                .font(Typography.caption).foregroundStyle(Palette.textTertiary)
            if accordion.map({ $0.button(forKey: MacKeyboard.bottomRow[6].code) == nil }) ?? true {
                KeyCap("M")
                Text("morph").font(Typography.caption).foregroundStyle(Palette.textTertiary)
            }
        }
    }

    /// The Mac rows an accordion plays, by their first keys: "1 Q A", "Q A".
    private static func playKeys(_ accordion: AccordionLayout) -> String {
        (0..<accordion.rows).compactMap { accordion.row($0).first?.key?.label }.joined(separator: " ")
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
            .background(RoundedRectangle(cornerRadius: 3).fill(Palette.ink.opacity(0.06)))
            .overlay(RoundedRectangle(cornerRadius: 3).strokeBorder(Palette.ink.opacity(0.08), lineWidth: 0.5))
    }
}

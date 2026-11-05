import SwiftUI

/// MIDI status: an activity LED plus the connected source name(s).
struct MIDIIndicator: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let names = controller.midi.sourceNames
        HStack(spacing: 7) {
            LED(isOn: controller.midi.activity)
            VStack(alignment: .leading, spacing: 1) {
                Text("midi")
                    .font(Typography.caption)
                    .tracking(1.2)
                    .foregroundStyle(Palette.textTertiary)
                Text(summary(names))
                    .font(Typography.readout)
                    .foregroundStyle(names.isEmpty ? Palette.textTertiary : Palette.textSecondary)
                    .lineLimit(1)
                    .frame(maxWidth: 150, alignment: .leading)
            }
        }
        .help(names.isEmpty ? "No MIDI sources connected" : "Connected: " + names.joined(separator: ", "))
    }

    private func summary(_ names: [String]) -> String {
        switch names.count {
        case 0: "No input"
        case 1: names[0]
        default: "\(names[0]) +\(names.count - 1)"
        }
    }
}

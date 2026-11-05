import SwiftUI

/// The chord name in large type, read from across the room while playing. It
/// sits over the visualiser, and the small button beside it hides it.
struct ChordDisplay: View {
    @Environment(EngineController.self) private var controller
    @AppStorage("showsChord") private var showsChord = true

    var body: some View {
        let display = controller.chordDisplay
        HStack(alignment: .firstTextBaseline, spacing: 12) {
            if showsChord, let chord = display.chord {
                VStack(alignment: .trailing, spacing: 0) {
                    Text(chord.name)
                        .font(.system(size: 46, weight: .semibold, design: .rounded))
                        .foregroundStyle(Palette.accentHot)
                        .glow(radius: 10, opacity: display.isDimmed ? 0 : 0.5)
                    if let alternate = chord.alternate {
                        Text(alternate)
                            .font(Typography.readout)
                            .foregroundStyle(Palette.textSecondary)
                    }
                }
                .lineLimit(1)
                .minimumScaleFactor(0.5)
                .opacity(display.isDimmed ? 0.3 : 1)
                .animation(.easeOut(duration: 0.6), value: display.isDimmed)
                .accessibilityElement(children: .combine)
                .accessibilityLabel("Chord: \(chord.name)")
            }
        }
        .padding(.trailing, 18)
        .frame(maxHeight: .infinity)
        .overlay(alignment: .topTrailing) {
            Button {
                showsChord.toggle()
            } label: {
                Text("chord")
                    .font(Typography.caption)
                    .fixedSize()
                    .foregroundStyle(showsChord ? Palette.accent : Palette.textTertiary)
                    .padding(6)
                    .contentShape(Rectangle())
            }
            .buttonStyle(.plain)
            .focusEffectDisabled()
            .help(showsChord ? "Hide the chord name" : "Show the chord name")
            .accessibilityLabel("Chord display")
            .accessibilityValue(showsChord ? "On" : "Off")
        }
    }
}

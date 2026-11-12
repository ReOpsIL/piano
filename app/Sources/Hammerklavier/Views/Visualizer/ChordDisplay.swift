import SwiftUI

/// The name of the chord being played, in the performance row beside the pedals.
///
/// It names what the hands hold, which helps while playing, so it lives by the
/// keys rather than over the spectrum. It fades away a few seconds after the keys
/// and the sustain pedal are let go, so an old chord never lingers. The small
/// caption beside it turns it off.
struct ChordDisplay: View {
    @Environment(EngineController.self) private var controller
    @AppStorage("showsChord") private var showsChord = true

    var body: some View {
        let display = controller.chordDisplay
        HStack(alignment: .firstTextBaseline, spacing: 8) {
            Button {
                showsChord.toggle()
            } label: {
                Text("chord")
                    .font(Typography.caption)
                    .fixedSize()
                    .foregroundStyle(showsChord ? Palette.accent : Palette.textSecondary)
                    .selectFrame(showsChevron: false)
            }
            .buttonStyle(.plain)
            .focusEffectDisabled()
            .help(showsChord ? "Hide the chord name" : "Show the name of the chord you play")
            .accessibilityLabel("Chord display")
            .accessibilityValue(showsChord ? "On" : "Off")

            HStack(alignment: .firstTextBaseline, spacing: 6) {
                if showsChord, let chord = display.chord {
                    Text(chord.name)
                        .font(.system(size: 22, weight: .semibold, design: .rounded))
                        .foregroundStyle(Palette.accentHot)
                        .glow(radius: 6, opacity: 0.4)
                    if let alternate = chord.alternate {
                        Text(alternate)
                            .font(Typography.readout)
                            .foregroundStyle(Palette.textSecondary)
                    }
                }
            }
            .lineLimit(1)
            .frame(minWidth: 110, alignment: .leading)
            .opacity(display.isDimmed ? 0 : 1)
            .animation(.easeOut(duration: 1.2), value: display.isDimmed)
            .accessibilityElement(children: .combine)
            .accessibilityLabel(display.chord.map { "Chord: \($0.name)" } ?? "No chord")
        }
    }
}

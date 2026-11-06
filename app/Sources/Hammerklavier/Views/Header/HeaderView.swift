import SwiftUI

/// The top bar, sharing its row with the window's traffic-light buttons:
/// wordmark · preset pill · MIDI · CPU/voices · meter · volume.
struct HeaderView: View {
    @Environment(EngineController.self) private var controller

    /// Room left for the traffic lights of the hidden-title-bar window.
    private static let trafficLightInset: CGFloat = 78

    var body: some View {
        HStack(spacing: 16) {
            Wordmark()
            Spacer(minLength: 12)
            HStack(spacing: 8) {
                PresetPill()
                RollButtons()
            }
            Spacer(minLength: 12)
            MIDIIndicator()
            divider
            PerformanceReadout()
            divider
            LevelMeter()
                .frame(width: 120)
            if let volume = controller.volume {
                VStack(spacing: 1) {
                    Knob(parameter: volume, diameter: 34, showsLabel: false)
                    Text(ParameterFormatter.string(for: volume.value, of: volume.descriptor))
                        .font(.system(size: 9, weight: .medium, design: .rounded).monospacedDigit())
                        .foregroundStyle(Palette.textTertiary)
                        .fixedSize()
                }
                .help(volume.descriptor.description)
            }
        }
        .padding(.leading, Self.trafficLightInset)
        .padding(.trailing, 4)
        .frame(height: 52)
    }

    private var divider: some View {
        Rectangle()
            .fill(Palette.hairline)
            .frame(width: 1, height: 22)
    }
}

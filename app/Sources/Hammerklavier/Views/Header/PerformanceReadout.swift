import SwiftUI

/// CPU load and active voice count, as two small captioned numbers.
struct PerformanceReadout: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let status = controller.status
        HStack(spacing: 14) {
            readout(caption: "cpu", value: "\(status.cpuPercent)%",
                    hot: status.cpuPercent >= 80)
            readout(caption: "voices", value: "\(status.activeVoices)", hot: false)
        }
        .help(status.sampleRate > 0
              ? String(format: "Engine running at %.1f kHz", status.sampleRate / 1000)
              : "Audio engine not running")
    }

    private func readout(caption: String, value: String, hot: Bool) -> some View {
        VStack(alignment: .leading, spacing: 1) {
            Text(caption)
                .font(Typography.caption)
                .tracking(1.2)
                .foregroundStyle(Palette.textTertiary)
            Text(value)
                .font(Typography.readout)
                .foregroundStyle(hot ? Palette.warning : Palette.textSecondary)
                .frame(minWidth: 30, alignment: .leading)
        }
    }
}

import SwiftUI

/// The CPU meter and active voice count. Click the meter for the details and the buffer setting.
struct PerformanceReadout: View {
    @Environment(EngineController.self) private var controller
    @State private var showsDetails = false

    var body: some View {
        let status = controller.status
        HStack(spacing: 14) {
            Button {
                showsDetails.toggle()
            } label: {
                CPUMeter(status: status)
            }
            .buttonStyle(.plain)
            .focusEffectDisabled()
            .help(summary(of: status))
            .accessibilityLabel("CPU")
            .accessibilityValue("\(status.cpuPercent) percent, \(status.overloads) clicks")
            .popover(isPresented: $showsDetails, arrowEdge: .bottom) {
                AudioHealthPanel().environment(controller)
            }

            VStack(alignment: .leading, spacing: 1) {
                Text("voices")
                    .font(Typography.caption)
                    .tracking(Typography.captionTracking)
                    .foregroundStyle(Palette.textTertiary)
                    .fixedSize()
                Text("\(status.activeVoices)")
                    .font(Typography.readout)
                    .foregroundStyle(Palette.textSecondary)
                    .frame(minWidth: 30, alignment: .leading)
            }
        }
    }

    private func summary(of status: EngineStatusModel) -> String {
        guard status.sampleRate > 0 else { return "Audio engine not running" }
        var text = "Average \(status.cpuPercent)%. Slowest recent callback \(status.peakPercent)% of its deadline; above 100% is a click."
        if status.overloads > 0 { text += " \(status.overloads) counted so far." }
        return text + " Click for details."
    }
}

/// A small bar: the fill is the average load, the mark the slowest recent callback. Its colour
/// follows the mark, because one slow callback is what you hear, and the average can hide it.
private struct CPUMeter: View {
    /// Above this share of the deadline a callback is getting close.
    private static let warningPercent = 70

    let status: EngineStatusModel

    var body: some View {
        VStack(alignment: .leading, spacing: 3) {
            HStack(spacing: 6) {
                Text("cpu")
                    .font(Typography.caption)
                    .tracking(Typography.captionTracking)
                    .foregroundStyle(Palette.textTertiary)
                    .fixedSize()
                Text("\(status.cpuPercent)%")
                    .font(Typography.readout)
                    .foregroundStyle(status.peakPercent >= Self.warningPercent ? colour : Palette.textSecondary)
                    .fixedSize()
                if status.overloads > 0 {
                    Text("\(status.overloads)")
                        .font(Typography.caption.bold())
                        .foregroundStyle(Palette.backgroundBottom)
                        .padding(.horizontal, 4)
                        .background(Capsule().fill(Palette.clip))
                }
            }
            GeometryReader { geometry in
                let width = geometry.size.width
                ZStack(alignment: .leading) {
                    Capsule().fill(Palette.well)
                    Capsule()
                        .fill(colour)
                        .frame(width: width * fraction(status.cpuPercent))
                    Rectangle()
                        .fill(Palette.textPrimary)
                        .frame(width: 2)
                        .offset(x: max(0, width * fraction(status.peakPercent) - 2))
                }
            }
            .frame(width: 72, height: 5)
        }
        .fixedSize()
    }

    private var colour: Color {
        if status.overloads > 0 || status.peakPercent >= 100 { return Palette.clip }
        return status.peakPercent >= Self.warningPercent ? Palette.warning : Palette.accent
    }

    private func fraction(_ percent: Int) -> CGFloat { CGFloat(min(percent, 100)) / 100 }
}

/// The figures behind the meter, and the one setting that trades delay against safety.
private struct AudioHealthPanel: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let status = controller.status
        VStack(alignment: .leading, spacing: 10) {
            Text("audio health")
                .font(Typography.groupLabel)
                .tracking(Typography.captionTracking)
                .foregroundStyle(Palette.textTertiary)

            Grid(alignment: .leading, horizontalSpacing: 18, verticalSpacing: 5) {
                row("Average load", "\(status.cpuPercent)%")
                row("Slowest callback", "\(status.peakPercent)% of deadline")
                row("Clicks counted", "\(status.overloads)")
                row("Quiet notes faded", "\(status.shedVoices)")
                row("Render threads", "\(status.renderThreads)")
                row("Key to sound", String(format: "about %.0f ms", status.output.keyToSoundSeconds * 1000))
            }

            HStack(spacing: 8) {
                fieldLabel("output")
                Menu {
                    Picker("Output", selection: Binding(get: { status.outputDeviceUID ?? "" },
                                                        set: { controller.setOutputDevice($0.isEmpty ? nil : $0) })) {
                        Text(defaultLabel(status)).tag("")
                        ForEach(status.outputDevices) { device in
                            Text(device.name).tag(device.uid)
                        }
                        if let uid = status.outputDeviceUID, !status.outputDevices.contains(where: { $0.uid == uid }) {
                            Text("Chosen device (not connected)").tag(uid)
                        }
                    }
                    .pickerStyle(.inline)
                } label: {
                    Text(outputLabel(status))
                        .font(Typography.control)
                        .foregroundStyle(Palette.accentHot)
                        .selectFrame(width: 190)
                }
                .menuStyle(.button)
                .buttonStyle(.plain)
                .menuIndicator(.hidden)
                .fixedSize()
                .accessibilityLabel("Output")
                .accessibilityValue(outputLabel(status))
            }

            HStack(spacing: 8) {
                fieldLabel("buffer")
                SegmentedChoice(options: AudioHost.bufferChoices.map { .init($0, bufferLabel($0)) },
                                selection: Binding(get: { controller.audioBufferFrames },
                                                   set: { controller.audioBufferFrames = $0 }))
                    .accessibilityLabel("Buffer")
            }

            Text("A shorter buffer answers faster. If you hear clicks, choose a longer one.")
                .font(Typography.caption)
                .foregroundStyle(Palette.textSecondary)
                .fixedSize(horizontal: false, vertical: true)

            Button("Clear counts", action: controller.resetAudioHealth)
                .buttonStyle(.capsule)
                .disabled(status.overloads == 0 && status.shedVoices == 0)
        }
        .padding(14)
        .frame(width: 280)
    }

    private func row(_ name: String, _ value: String) -> some View {
        GridRow {
            Text(name)
                .font(Typography.caption)
                .foregroundStyle(Palette.textSecondary)
            Text(value)
                .font(Typography.readout)
                .foregroundStyle(Palette.textPrimary)
        }
    }

    /// A select box's caption: small caps, the width of the longest so the boxes line up.
    private func fieldLabel(_ text: String) -> some View {
        Text(text)
            .font(Typography.caption)
            .tracking(Typography.captionTracking)
            .foregroundStyle(Palette.textTertiary)
            .frame(width: 46, alignment: .leading)
    }

    /// The name shown in the output select box: the chosen device's, as the menu would tick it.
    private func outputLabel(_ status: EngineStatusModel) -> String {
        guard let uid = status.outputDeviceUID else { return defaultLabel(status) }
        return status.outputDevices.first { $0.uid == uid }?.name ?? "Chosen device (not connected)"
    }

    private func defaultLabel(_ status: EngineStatusModel) -> String {
        guard status.outputDeviceUID == nil, !status.output.deviceName.isEmpty else { return "System default" }
        return "System default (\(status.output.deviceName))"
    }

    private func bufferLabel(_ frames: UInt32) -> String {
        let rate = controller.status.sampleRate > 0 ? controller.status.sampleRate : 48_000
        return String(format: "%.1f ms", Double(frames) / rate * 1000)
    }
}

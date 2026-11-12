import SwiftUI

/// Record and play, at the end of the page tabs. The formats a take is saved in are
/// in the menu beside them: they are set once, not while playing.
struct TransportBar: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        @Bindable var take = controller.take
        HStack(spacing: 12) {
            if let message = take.message {
                Text(message)
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textSecondary)
                    .lineLimit(1)
            }
            Button(action: controller.score.toggle) {
                Image(systemName: "music.note.list")
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(controller.score.isShown ? Palette.led : Palette.textSecondary)
                    .frame(width: 22, height: 18)
                    .contentShape(Rectangle())
            }
            .help(controller.score.isShown ? "Hide the score" : "Show the take opened as a score above the keys, with its chords")
            .accessibilityLabel(controller.score.isShown ? "Hide score" : "Show score")

            DemoButton()
            LoopControls()
            PracticeButton()
            Text(Self.timeText(take.seconds))
                .font(Typography.readout)
                .foregroundStyle(take.isRecording ? Palette.warning : Palette.textSecondary)
                .frame(width: 46, alignment: .trailing)

            Button(action: controller.toggleRecording) {
                Image(systemName: take.isRecording ? "stop.fill" : "circle.fill")
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(take.isRecording ? Palette.textPrimary : Palette.warning)
                    .frame(width: 22, height: 18)
                    .contentShape(Rectangle())
            }
            .help(take.isRecording ? "Stop recording" : "Record a take")
            .accessibilityLabel(take.isRecording ? "Stop recording" : "Record")

            Button(action: controller.togglePlayback) {
                Image(systemName: take.isPlaying ? "stop.fill" : "play.fill")
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(take.loadedLength > 0 ? Palette.textPrimary : Palette.textTertiary)
                    .frame(width: 22, height: 18)
                    .contentShape(Rectangle())
            }
            .disabled(take.loadedLength == 0)
            .help(take.loadedName.map { "Play \($0) with the current sound" } ?? "Record or open a take to play it")
            .accessibilityLabel(take.isPlaying ? "Stop playback" : "Play")

            Menu {
                Button("Open Take…", action: controller.openTake)
                Button("Show Takes in Finder", action: controller.revealTakes)
                Section("Save takes as") {
                    Toggle("WAV", isOn: $take.formats.wav)
                    Toggle("AAC", isOn: $take.formats.aac)
                    Toggle("MIDI", isOn: $take.formats.midi)
                }
                .disabled(take.isRecording)
            } label: {
                Image(systemName: "ellipsis")
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(Palette.textSecondary)
                    .frame(width: 22, height: 18)
            }
            .menuStyle(.borderlessButton)
            .menuIndicator(.hidden)
            .fixedSize()
            .help("Open a take, show takes in Finder, or choose the formats takes are saved in")
            .accessibilityLabel("Takes")
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
    }

    private static func timeText(_ seconds: Double) -> String {
        let total = Int(seconds)
        return String(format: "%d:%02d.%d", total / 60, total % 60, Int(seconds * 10) % 10)
    }
}

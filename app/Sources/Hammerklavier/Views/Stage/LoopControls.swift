import PianoEngine
import SwiftUI

/// The looper's button and the tempo, beside the record button.
struct LoopControls: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let loop = controller.loop
        let band = controller.band
        HStack(spacing: 8) {
            Button(action: controller.tapTempo) {
                Text("\(Int(band.isPlaying ? band.tempo : controller.tempo?.value ?? 120))")
                    .font(Typography.readout)
                    .foregroundStyle(Palette.textSecondary)
                    .frame(width: 30, alignment: .trailing)
                    .contentShape(Rectangle())
            }
            .help("Tempo. Tap here or press \\ in time to set it.")
            .accessibilityLabel("Tap tempo")

            Button(action: band.togglePlay) {
                Image(systemName: "guitars")
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(band.isPlaying ? Palette.led : Palette.textTertiary)
                    .frame(width: 18, height: 18)
                    .contentShape(Rectangle())
            }
            .help(band.isPlaying ? "End the band on a last chord at the next bar." : "Start the band. The Band page chooses what it plays.")
            .accessibilityLabel(band.isPlaying ? "End the band" : "Start the band")

            Button(action: controller.toggleFreeze) {
                Image(systemName: "snowflake")
                    .font(.system(size: 11, weight: .semibold))
                    .foregroundStyle(controller.isFrozen ? Palette.accentHot : Palette.textTertiary)
                    .frame(width: 18, height: 18)
                    .contentShape(Rectangle())
            }
            .help("Freeze: hold what you just played in a Live cloud. The ` key does the same.")
            .accessibilityLabel(controller.isFrozen ? "Release the frozen cloud" : "Freeze")

            Button { controller.loopNext() } label: {
                ZStack {
                    Circle()
                        .strokeBorder(Palette.hairline, lineWidth: 2)
                    Circle()
                        .trim(from: 0, to: loop.progress)
                        .rotation(.degrees(-90))
                        .stroke(colour(loop), lineWidth: 2)
                    Image(systemName: "repeat")
                        .font(.system(size: 8, weight: .bold))
                        .foregroundStyle(colour(loop))
                }
                .frame(width: 18, height: 18)
                .contentShape(Rectangle())
            }
            .help("Loop: \(loop.nextAction). Tab does the same; Shift-Tab stops, and the menu clears.")
            .accessibilityLabel("Loop")
            .accessibilityValue(loop.nextAction)
            .contextMenu {
                Button("Stop Loop") { controller.loopStop() }.disabled(!loop.hasLoop)
                Button("Clear Loop") { controller.loopClear() }.disabled(!loop.hasLoop)
            }
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
    }

    private func colour(_ loop: LoopModel) -> Color {
        switch loop.state {
        case HK_LOOP_RECORDING: Palette.clip
        case HK_LOOP_OVERDUBBING: Palette.warning
        case HK_LOOP_PLAYING: Palette.led
        case HK_LOOP_ARMED: Palette.accentHot
        default: loop.hasLoop ? Palette.textSecondary : Palette.textTertiary
        }
    }
}

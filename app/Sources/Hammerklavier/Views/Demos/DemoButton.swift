import SwiftUI

/// The Demos button by the transport, and the list of demos it opens.
struct DemoButton: View {
    @Environment(EngineController.self) private var controller
    @State private var isOpen = false

    var body: some View {
        let isPlaying = controller.demos.playing != nil
        Button {
            isOpen.toggle()
        } label: {
            HStack(spacing: 5) {
                Image(systemName: isPlaying ? "waveform" : "music.note")
                    .font(.system(size: 10, weight: .semibold))
                Text("DEMOS")
                    .font(Typography.groupLabel)
                    .tracking(1.2)
                    .fixedSize()
            }
            .foregroundStyle(isPlaying ? Palette.accentHot : Palette.textSecondary)
            .padding(.horizontal, 9)
            .frame(height: 20)
            .background(Capsule().fill(Palette.well))
            .overlay(Capsule().strokeBorder(isPlaying ? Palette.accent.opacity(0.5) : Palette.hairline, lineWidth: 1))
            .contentShape(Capsule())
            .fixedSize()
        }
        .help("Hear what this instrument can do")
        .accessibilityLabel("Demos")
        .accessibilityValue(controller.demos.playing?.title ?? "")
        .popover(isPresented: $isOpen, arrowEdge: .bottom) {
            DemoList(player: controller.demos)
        }
    }
}

private struct DemoList: View {
    let player: DemoPlayer

    var body: some View {
        VStack(alignment: .leading, spacing: 2) {
            Text("DEMOS")
                .font(Typography.groupLabel)
                .tracking(1.6)
                .foregroundStyle(Palette.textTertiary)
                .padding(.horizontal, 10)
                .padding(.bottom, 4)
            ForEach(Demo.all) { demo in
                DemoRow(demo: demo, player: player)
            }
            Text("All made from this instrument's own patches.")
                .font(Typography.caption)
                .foregroundStyle(Palette.textSecondary)
                .padding(.horizontal, 10)
                .padding(.top, 6)
        }
        .padding(12)
        .frame(width: 360)
        .background(Palette.surfaceBottom)
    }
}

private struct DemoRow: View {
    let demo: Demo
    let player: DemoPlayer

    @State private var isHovering = false

    var body: some View {
        let isPlaying = player.playing == demo
        Button {
            player.toggle(demo)
        } label: {
            HStack(spacing: 10) {
                Image(systemName: isPlaying ? "stop.fill" : "play.fill")
                    .font(.system(size: 11))
                    .foregroundStyle(isPlaying ? Palette.accentHot : Palette.textSecondary)
                    .frame(width: 18)
                VStack(alignment: .leading, spacing: 2) {
                    Text(demo.title)
                        .font(Typography.knobLabel)
                        .foregroundStyle(isPlaying ? Palette.accentHot : Palette.textPrimary)
                    Text(demo.summary)
                        .font(Typography.caption)
                        .foregroundStyle(Palette.textTertiary)
                        .lineLimit(1)
                    if isPlaying {
                        ProgressView(value: player.progress)
                            .progressViewStyle(.linear)
                            .tint(Palette.accent)
                    }
                }
                Spacer(minLength: 0)
            }
            .padding(.horizontal, 10)
            .padding(.vertical, 6)
            .background(RoundedRectangle(cornerRadius: 8, style: .continuous)
                .fill(isHovering || isPlaying ? Palette.surfaceTop : Color.clear))
            .contentShape(Rectangle())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .onHover { isHovering = $0 }
        .accessibilityLabel(demo.title)
        .accessibilityValue(isPlaying ? "Playing" : "")
        .accessibilityHint(demo.summary)
    }
}

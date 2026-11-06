import SwiftUI

/// The instrument window: header, visualiser, parameter cards, pedals and the
/// keyboard, stacked on a graphite gradient that runs under the title bar,
/// with the preset library presented over everything when open.
struct RootView: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        VStack(spacing: 12) {
            HeaderView()
            PartStrip()
            // Spare height is shared by the visualiser and the keyboard; the
            // parameter cards always take exactly the height they need.
            SpectrumView()
                .overlay(alignment: .trailing) { ChordDisplay() }
                .frame(minHeight: 48, maxHeight: 300)
            ParameterArea()
                .fixedSize(horizontal: false, vertical: true)
            PedalRow()
            KeyboardView()
                .frame(minHeight: 118, maxHeight: 188)
        }
        .padding(.horizontal, 22)
        .padding(.bottom, 18)
        .clickThrough()
        .background(background)
        .overlay(alignment: .top) {
            if let problem = controller.problem {
                ProblemBanner(message: problem)
                    .padding(.top, 58)
            }
        }
        .overlay { if controller.isStageViewOpen { StageView() } }
        .overlay { LibraryOverlay() }
        .ignoresSafeArea()
    }

    private var background: some View {
        ZStack {
            LinearGradient(colors: [Palette.backgroundTop, Palette.backgroundBottom],
                           startPoint: .top, endPoint: .bottom)
            // A faint warm pool of light behind the parameter area.
            RadialGradient(colors: [Palette.accent.opacity(0.045), .clear],
                           center: UnitPoint(x: 0.5, y: 0.35), startRadius: 0, endRadius: 700)
        }
        .ignoresSafeArea()
    }
}

/// A small, unobtrusive warning pill for audio/MIDI setup problems.
private struct ProblemBanner: View {
    let message: String

    var body: some View {
        Label(message, systemImage: "exclamationmark.triangle.fill")
            .font(.system(size: 11, weight: .medium))
            .foregroundStyle(Palette.warning)
            .padding(.horizontal, 12)
            .padding(.vertical, 6)
            .background(Capsule().fill(Color.black.opacity(0.7)))
            .overlay(Capsule().strokeBorder(Palette.warning.opacity(0.4), lineWidth: 1))
    }
}

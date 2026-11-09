import SwiftUI

/// Real-time spectrum analyser with a faint waveform overlay.
///
/// Driven by `TimelineView(.animation)` so it redraws in step with the display
/// (and stops automatically when the window is hidden); all drawing is a single
/// Canvas pass. The analyser does the DSP; this view only turns its 0...1 band
/// values into a smooth gradient-filled curve with a glowing edge.
struct SpectrumView: View {
    @Environment(EngineController.self) private var controller
    @State private var analyzer = SpectrumAnalyzer()

    /// Frequencies that get a faint grid line and label.
    private static let gridFrequencies: [(Double, String)] = [
        (50, "50"), (100, "100"), (200, "200"), (500, "500"),
        (1000, "1k"), (2000, "2k"), (5000, "5k"), (10000, "10k"),
    ]

    var body: some View {
        TimelineView(.animation(minimumInterval: 1 / 60, paused: isSilent)) { timeline in
            Canvas { context, size in
                let engine = controller.currentEngine
                analyzer.update(engine: engine, sampleRate: engine?.sampleRate ?? 48_000, now: timeline.date)
                drawGrid(in: &context, size: size, sampleRate: engine?.sampleRate ?? 48_000)
                drawWaveform(in: &context, size: size)
                drawSpectrum(in: &context, size: size)
            }
        }
        .recessedWell(cornerRadius: 12)
        .overlay(alignment: .topLeading) {
            Text("spectrum")
                .groupLabelStyle()
                .foregroundStyle(Palette.textTertiary)
                .padding(.leading, 14)
                .padding(.top, 9)
        }
        .accessibilityHidden(true)
    }

    /// True when nothing can be on screen: no sounding voices and both meters
    /// resting at the floor. The meters fall slower than the spectrum, so by the
    /// time this flips the curve has fully decayed. Pausing the timeline then
    /// drops the idle cost of the visualiser to zero.
    private var isSilent: Bool {
        controller.status.activeVoices == 0
            && controller.meters.left <= LevelMeterModel.floor + 0.1
            && controller.meters.right <= LevelMeterModel.floor + 0.1
    }

    // MARK: Drawing

    /// x position (0...width) of a frequency on the analyser's log axis.
    private func x(for frequency: Double, width: CGFloat, sampleRate: Double) -> CGFloat {
        let maxF = min(20_000, sampleRate / 2)
        let t = log(frequency / SpectrumAnalyzer.minFrequency) / log(maxF / SpectrumAnalyzer.minFrequency)
        return width * CGFloat(t)
    }

    private func drawGrid(in context: inout GraphicsContext, size: CGSize, sampleRate: Double) {
        for (frequency, label) in Self.gridFrequencies {
            let x = x(for: frequency, width: size.width, sampleRate: sampleRate)
            context.fill(Path(CGRect(x: x, y: 0, width: 0.5, height: size.height)),
                         with: .color(Palette.ink.opacity(0.045)))
            context.draw(Text(label)
                            .font(.system(size: 8.5, weight: .medium, design: .rounded))
                            .foregroundStyle(Palette.textTertiary.opacity(0.8)),
                         at: CGPoint(x: x + 3, y: size.height - 8), anchor: .leading)
        }
        for fraction in [0.25, 0.5, 0.75] {
            let y = size.height * fraction
            context.fill(Path(CGRect(x: 0, y: y, width: size.width, height: 0.5)),
                         with: .color(Palette.ink.opacity(0.03)))
        }
    }

    private func drawWaveform(in context: inout GraphicsContext, size: CGSize) {
        let samples = analyzer.waveform
        guard samples.count > 1, !analyzer.isIdle else { return }
        var path = Path()
        let midY = size.height * 0.5
        let scale = size.height * 0.9
        let step = size.width / CGFloat(samples.count - 1)
        for (i, sample) in samples.enumerated() {
            let point = CGPoint(x: CGFloat(i) * step, y: midY - CGFloat(sample.clamped(to: -1...1)) * scale)
            if i == 0 { path.move(to: point) } else { path.addLine(to: point) }
        }
        context.stroke(path, with: .color(Palette.textPrimary.opacity(0.10)), lineWidth: 1)
    }

    private func drawSpectrum(in context: inout GraphicsContext, size: CGSize) {
        let bands = analyzer.bands
        guard bands.count > 1, !analyzer.isIdle else { return }
        let top: CGFloat = 22, bottom = size.height - 2
        let height = bottom - top
        let step = size.width / CGFloat(bands.count - 1)

        // Smooth curve: quadratic segments through midpoints between bands.
        var line = Path()
        func point(_ i: Int) -> CGPoint {
            CGPoint(x: CGFloat(i) * step, y: bottom - CGFloat(bands[i]) * height)
        }
        line.move(to: point(0))
        for i in 1..<bands.count {
            let p0 = point(i - 1), p1 = point(i)
            line.addQuadCurve(to: CGPoint(x: (p0.x + p1.x) / 2, y: (p0.y + p1.y) / 2), control: p0)
        }
        line.addLine(to: point(bands.count - 1))

        var fill = line
        fill.addLine(to: CGPoint(x: size.width, y: bottom))
        fill.addLine(to: CGPoint(x: 0, y: bottom))
        fill.closeSubpath()

        context.fill(fill, with: .linearGradient(
            Gradient(colors: [Palette.accent.opacity(0.42), Palette.accentDeep.opacity(0.12), .clear]),
            startPoint: CGPoint(x: 0, y: top), endPoint: CGPoint(x: 0, y: bottom)))

        // Glow pass, then the crisp line on top.
        context.drawLayer { layer in
            layer.addFilter(.blur(radius: 5))
            layer.stroke(line, with: .color(Palette.accent.opacity(0.75)), lineWidth: 3)
        }
        context.stroke(line, with: .linearGradient(
            Gradient(colors: [Palette.accentDeep, Palette.accent, Palette.accentHot]),
            startPoint: .zero, endPoint: CGPoint(x: size.width, y: 0)), lineWidth: 1.4)
    }
}

import SwiftUI
import Voicing

/// One quantity over the 88 keys: neutral in the middle, more above, less below. Click a key to
/// select it; drag up or down to change it, its neighbours following with the reach. The dots are
/// the curve's peaks and dips: grab one to move it the way it was made. A tick under a key marks
/// that some quantity is voiced there.
struct VoicingCurveView: View {
    let quantity: VoicingQuantity
    @Environment(EngineController.self) private var controller
    /// The key a drag is moving, fixed at its start.
    @State private var draggedKey: Int?

    private static let inset = EdgeInsets(top: 12, leading: 52, bottom: 20, trailing: 10)

    var body: some View {
        let voicing = controller.voicing
        let amounts = voicing.amounts(quantity)
        let handles = VoicingCurve.handles(amounts)
        let voicedKeys = (0..<VoicingCurve.keyCount).filter { voicing.isVoiced(key: $0) }
        let selected = voicing.selectedKey
        GeometryReader { proxy in
            let plot = Self.plotRect(in: proxy.size)
            Canvas { context, _ in
                draw(in: context, plot: plot, amounts: amounts, handles: handles, voicedKeys: voicedKeys,
                     selected: selected)
            }
            .contentShape(Rectangle())
            .gesture(drag(plot: plot, handles: handles))
            .overlay(alignment: .topLeading) { scaleLabels(plot: plot) }
        }
        .frame(minHeight: 120)
        .accessibilityElement()
        .accessibilityLabel("\(quantity.name) over the keys")
        .accessibilityValue("\(VoicingCurve.keyName(selected)): \(quantity.format(voicing.amount(quantity)))")
        .accessibilityAdjustableAction { direction in
            let step: Float = direction == .increment ? 0.05 : -0.05
            voicing.set(quantity, to: voicing.amount(quantity) + step)
        }
    }

    // MARK: Geometry

    private static func plotRect(in size: CGSize) -> CGRect {
        CGRect(x: inset.leading, y: inset.top,
               width: max(1, size.width - inset.leading - inset.trailing),
               height: max(1, size.height - inset.top - inset.bottom))
    }

    private static func x(of key: Int, in plot: CGRect) -> CGFloat {
        plot.minX + (CGFloat(key) + 0.5) / CGFloat(VoicingCurve.keyCount) * plot.width
    }

    private static func y(of amount: Float, in plot: CGRect) -> CGFloat {
        plot.midY - CGFloat(amount) * plot.height / 2
    }

    private static func key(at x: CGFloat, in plot: CGRect) -> Int {
        let k = Int(((x - plot.minX) / plot.width * CGFloat(VoicingCurve.keyCount)).rounded(.down))
        return min(max(k, 0), VoicingCurve.keyCount - 1)
    }

    private static func amount(at y: CGFloat, in plot: CGRect) -> Float {
        Float(min(max((plot.midY - y) / (plot.height / 2), -1), 1))
    }

    // MARK: Drawing

    private func draw(in context: GraphicsContext, plot: CGRect, amounts: [Float], handles: [Int],
                      voicedKeys: [Int], selected: Int) {
        // Octaves: a line at every C.
        for key in stride(from: 3, to: VoicingCurve.keyCount, by: 12) {
            let x = Self.x(of: key, in: plot) - plot.width / CGFloat(VoicingCurve.keyCount) / 2
            var line = Path()
            line.move(to: CGPoint(x: x, y: plot.minY))
            line.addLine(to: CGPoint(x: x, y: plot.maxY))
            context.stroke(line, with: .color(Palette.ink.opacity(0.06)), lineWidth: 1)
            context.draw(Text(VoicingCurve.keyName(key)).font(Typography.caption).foregroundStyle(Palette.textTertiary),
                         at: CGPoint(x: x + 2, y: plot.maxY + 10), anchor: .leading)
        }
        // Neutral, and the ends of the range.
        for (amount, opacity) in [(Float(0), 0.22), (1, 0.07), (-1, 0.07)] {
            var line = Path()
            let y = Self.y(of: amount, in: plot)
            line.move(to: CGPoint(x: plot.minX, y: y))
            line.addLine(to: CGPoint(x: plot.maxX, y: y))
            context.stroke(line, with: .color(Palette.ink.opacity(opacity)), lineWidth: 1)
        }
        // The selected key.
        let sx = Self.x(of: selected, in: plot)
        let keyWidth = plot.width / CGFloat(VoicingCurve.keyCount)
        context.fill(Path(CGRect(x: sx - keyWidth / 2, y: plot.minY, width: keyWidth, height: plot.height)),
                     with: .color(Palette.accent.opacity(0.12)))
        // Keys voiced in any quantity.
        for key in voicedKeys {
            let x = Self.x(of: key, in: plot)
            context.fill(Path(CGRect(x: x - keyWidth * 0.3, y: plot.maxY - 3, width: keyWidth * 0.6, height: 3)),
                         with: .color(Palette.accent.opacity(0.35)))
        }
        // The curve, filled from neutral.
        var curve = Path()
        var fill = Path()
        fill.move(to: CGPoint(x: Self.x(of: 0, in: plot), y: plot.midY))
        for key in 0..<VoicingCurve.keyCount {
            let point = CGPoint(x: Self.x(of: key, in: plot), y: Self.y(of: amounts[key], in: plot))
            if key == 0 { curve.move(to: point) } else { curve.addLine(to: point) }
            fill.addLine(to: point)
        }
        fill.addLine(to: CGPoint(x: Self.x(of: VoicingCurve.keyCount - 1, in: plot), y: plot.midY))
        fill.closeSubpath()
        context.fill(fill, with: .color(Palette.accent.opacity(0.10)))
        context.stroke(curve, with: .color(Palette.accent), style: StrokeStyle(lineWidth: 1.6, lineJoin: .round))
        // Handles.
        for key in handles {
            let center = CGPoint(x: Self.x(of: key, in: plot), y: Self.y(of: amounts[key], in: plot))
            let dot = Path(ellipseIn: CGRect(x: center.x - 3.5, y: center.y - 3.5, width: 7, height: 7))
            context.fill(dot, with: .color(Palette.accentHot))
        }
        // The selected key's point.
        let point = CGPoint(x: sx, y: Self.y(of: amounts[selected], in: plot))
        context.stroke(Path(ellipseIn: CGRect(x: point.x - 5, y: point.y - 5, width: 10, height: 10)),
                       with: .color(Palette.textPrimary), lineWidth: 1.5)
    }

    private func scaleLabels(plot: CGRect) -> some View {
        ZStack(alignment: .topLeading) {
            ForEach([Float(1), 0, -1], id: \.self) { amount in
                Text(quantity.format(amount))
                    .font(Typography.caption)
                    .foregroundStyle(Palette.textTertiary)
                    .frame(width: plot.minX - 8, alignment: .trailing)
                    .position(x: (plot.minX - 8) / 2, y: Self.y(of: amount, in: plot))
            }
        }
        .allowsHitTesting(false)
    }

    // MARK: Editing

    private func drag(plot: CGRect, handles: [Int]) -> some Gesture {
        DragGesture(minimumDistance: 0)
            .onChanged { drag in
                let voicing = controller.voicing
                let key: Int
                if let draggedKey {
                    key = draggedKey
                } else {
                    // A drag that starts near a peak or dip moves it; anywhere else, the key under it.
                    let under = Self.key(at: drag.startLocation.x, in: plot)
                    key = handles.min { abs($0 - under) < abs($1 - under) }.flatMap { abs($0 - under) <= 1 ? $0 : nil } ?? under
                    draggedKey = key
                    voicing.selectedKey = key
                }
                // A click only selects; moving changes the key.
                guard abs(drag.translation.height) > 2 || abs(drag.translation.width) > 2 else { return }
                voicing.set(quantity, to: Self.amount(at: drag.location.y, in: plot), key: key)
            }
            .onEnded { _ in
                draggedKey = nil
                controller.voicing.endGesture()
            }
    }
}

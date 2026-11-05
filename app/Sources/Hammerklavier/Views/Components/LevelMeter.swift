import SwiftUI

/// Horizontal stereo peak meter (two thin bars) with peak-hold ticks.
///
/// The ballistics live in `LevelMeterModel`; this view only maps dBFS to
/// width. The bar's gradient is fixed to the *full* meter width and revealed
/// by a mask, so colours stay anchored to levels (amber up to -6 dB, orange to
/// 0 dB, red above) instead of stretching with the bar.
struct LevelMeter: View {
    @Environment(EngineController.self) private var controller

    var body: some View {
        let meters = controller.meters
        VStack(spacing: 3) {
            bar(level: meters.left, hold: meters.holdLeft)
            bar(level: meters.right, hold: meters.holdRight)
        }
        .padding(5)
        .recessedWell(cornerRadius: 6)
        .help("Output peak level (dBFS)")
        .accessibilityLabel("Output level")
    }

    private func bar(level: Float, hold: Float) -> some View {
        GeometryReader { proxy in
            let width = proxy.size.width
            let fill = width * LevelMeterModel.fraction(level)
            let holdX = width * LevelMeterModel.fraction(hold)
            ZStack(alignment: .leading) {
                Capsule().fill(Color.white.opacity(0.05))
                gradient
                    .mask(alignment: .leading) {
                        Rectangle().frame(width: fill)
                    }
                    .clipShape(Capsule())
                    .glow(radius: 3, opacity: 0.5)
                if hold > LevelMeterModel.floor + 0.5 {
                    Rectangle()
                        .fill(hold > 0 ? Palette.clip : Palette.accentHot)
                        .frame(width: 1.5)
                        .offset(x: max(holdX - 1.5, 0))
                }
            }
        }
        .frame(height: 4)
    }

    /// Fixed colour zones along the scale.
    private var gradient: LinearGradient {
        let warn = LevelMeterModel.fraction(-6)
        let zero = LevelMeterModel.fraction(0)
        return LinearGradient(stops: [
            .init(color: Palette.accentDeep, location: 0),
            .init(color: Palette.accent, location: warn * 0.85),
            .init(color: Palette.warning, location: warn),
            .init(color: Palette.warning, location: zero - 0.001),
            .init(color: Palette.clip, location: zero),
        ], startPoint: .leading, endPoint: .trailing)
    }
}

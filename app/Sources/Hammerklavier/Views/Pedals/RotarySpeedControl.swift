import SwiftUI

/// The organ's rotary speaker switch for the pedal row: a wide pill with an
/// animated rotor glyph and two large Slow / Fast segments.
///
/// It drives the "rotary_speed" choice parameter (Slow|Fast|Stop). "Stop" is
/// a sound-design setting reached from the Rotary card; while stopped, both
/// segments are dark and the caption says so, and either segment restarts the
/// rotors. The glyph spins with simulated inertia so the display, like the
/// sound, takes a moment to speed up and slow down.
struct RotarySpeedControl: View {
    let parameter: ParameterState

    @Environment(EngineController.self) private var controller

    private enum Speed: Int { case slow = 0, fast = 1, stop = 2 }

    private var speed: Speed {
        Speed(rawValue: Int((parameter.value - parameter.descriptor.minValue).rounded())) ?? .slow
    }

    var body: some View {
        HStack(spacing: 12) {
            RotorGlyph(targetRate: rate(for: speed))
                .frame(width: 22, height: 22)
            VStack(alignment: .leading, spacing: 0) {
                Text("rotary")
                    .font(Typography.groupLabel)
                    .tracking(1.6)
                    .foregroundStyle(Palette.textPrimary)
                Text(speed == .stop ? "stopped" : "mod wheel")
                    .font(Typography.caption)
                    .foregroundStyle(speed == .stop ? Palette.warning.opacity(0.8) : Palette.textTertiary)
            }
            .fixedSize()
            Spacer(minLength: 8)
            HStack(spacing: 4) {
                segment("Slow", value: .slow)
                segment("Fast", value: .fast)
            }
            .padding(3)
            .background(Capsule().fill(Palette.well))
        }
        .padding(.leading, 14)
        .padding(.trailing, 3)
        .frame(height: 34)
        .background(Capsule().fill(Palette.surfaceBottom))
        .overlay(Capsule().strokeBorder(speed == .fast ? Palette.accent.opacity(0.5) : Palette.hairline, lineWidth: 1))
        .glow(radius: 8, opacity: speed == .fast ? 0.3 : 0)
        .animation(.spring(response: 0.3, dampingFraction: 0.8), value: speed)
        .help(parameter.descriptor.description)
        .accessibilityElement(children: .contain)
        .accessibilityLabel("Rotary speed")
    }

    private func segment(_ title: String, value: Speed) -> some View {
        let isOn = speed == value
        return Button {
            controller.setValue(parameter.descriptor.minValue + Float(value.rawValue), for: parameter)
        } label: {
            Text(title.lowercased())
                .font(Typography.groupLabel)
                .tracking(1.4)
                .foregroundStyle(isOn ? Palette.accentHot : Palette.textSecondary)
                .frame(width: 96, height: 26)
                .background {
                    if isOn {
                        Capsule()
                            .fill(LinearGradient(colors: [Palette.accentDeep.opacity(0.6), Palette.accent.opacity(0.35)],
                                                 startPoint: .leading, endPoint: .trailing))
                            .overlay(Capsule().strokeBorder(Palette.accent.opacity(0.6), lineWidth: 1))
                    }
                }
                .contentShape(Capsule())
        }
        .buttonStyle(.plain)
        .focusEffectDisabled()
        .accessibilityAddTraits(isOn ? .isSelected : [])
    }

    /// Displayed revolutions per second. Slower than the real rotors (≈0.8 and
    /// ≈6.7 Hz) so the glyph reads as "turning" rather than strobing.
    private func rate(for speed: Speed) -> Double {
        switch speed {
        case .slow: 0.45
        case .fast: 2.2
        case .stop: 0
        }
    }
}

/// A two-horned rotor seen from above, spinning toward `targetRate`
/// (rev/s) with first-order inertia.
private struct RotorGlyph: View {
    let targetRate: Double

    @State private var motion = RotorMotion()

    var body: some View {
        TimelineView(.animation(minimumInterval: 1 / 60, paused: targetRate == 0 && motion.isAtRest)) { timeline in
            Canvas { context, size in
                let angle = motion.advance(to: timeline.date, targetRate: targetRate)
                let center = CGPoint(x: size.width / 2, y: size.height / 2)
                let radius = min(size.width, size.height) / 2
                context.stroke(Path(ellipseIn: CGRect(x: 1, y: 1, width: size.width - 2, height: size.height - 2)),
                               with: .color(Palette.textTertiary.opacity(0.6)), lineWidth: 1)
                var horn = Path()
                horn.move(to: CGPoint(x: -radius * 0.78, y: 0))
                horn.addLine(to: CGPoint(x: radius * 0.78, y: 0))
                context.translateBy(x: center.x, y: center.y)
                context.rotate(by: .radians(angle))
                context.stroke(horn, with: .color(Palette.accent), style: StrokeStyle(lineWidth: 2.5, lineCap: .round))
                context.fill(Path(ellipseIn: CGRect(x: radius * 0.5, y: -3, width: 6, height: 6)),
                             with: .color(Palette.accentHot))
                context.fill(Path(ellipseIn: CGRect(x: -2, y: -2, width: 4, height: 4)), with: .color(Palette.textSecondary))
            }
        }
        .accessibilityHidden(true)
    }
}

/// Integrates the rotor's displayed angle. A reference type so the
/// per-frame update does not invalidate the view.
@MainActor
private final class RotorMotion {
    private var angle: Double = 0
    private var rate: Double = 0
    private var last: Date?

    /// Time constant of the speed change (the real horn takes about a second).
    private static let inertia: Double = 0.7

    var isAtRest: Bool { rate < 0.01 }

    func advance(to date: Date, targetRate: Double) -> Double {
        let dt = min(last.map { date.timeIntervalSince($0) } ?? 0, 0.1)
        last = date
        rate += (targetRate - rate) * (1 - exp(-dt / Self.inertia))
        angle = (angle + 2 * .pi * rate * dt).truncatingRemainder(dividingBy: 2 * .pi)
        return angle
    }
}

import SwiftUI

/// Angle math shared by the knob's track, value arc and pointer.
///
/// The knob sweeps 270°: from 7:30 (minimum) clockwise through 12 o'clock to
/// 4:30 (maximum), leaving the 90° gap at the bottom like a hardware pot.
/// SwiftUI angles are measured clockwise from +x (because y points down), so
/// the minimum sits at 135° and the maximum at 135° + 270° = 405°.
enum KnobGeometry {
    static let startDegrees: Double = 135
    static let sweepDegrees: Double = 270

    /// Angle for a normalised position 0...1.
    static func angle(for position: Double) -> Angle {
        .degrees(startDegrees + sweepDegrees * position.clamped(to: 0...1))
    }

    /// Point on a circle of `radius` around `center` at the given position.
    static func point(for position: Double, center: CGPoint, radius: CGFloat) -> CGPoint {
        let radians = angle(for: position).radians
        return CGPoint(x: center.x + radius * CGFloat(cos(radians)),
                       y: center.y + radius * CGFloat(sin(radians)))
    }
}

/// An arc of the knob's 270° sweep between two normalised positions (in either
/// order — bipolar arcs may run "backwards" from the centre).
struct KnobArc: Shape {
    var from: Double
    var to: Double

    func path(in rect: CGRect) -> Path {
        let lo = min(from, to), hi = max(from, to)
        var path = Path()
        guard hi - lo > 0.0005 else { return path }
        let center = CGPoint(x: rect.midX, y: rect.midY)
        let radius = min(rect.width, rect.height) / 2
        path.addArc(center: center, radius: radius,
                    startAngle: KnobGeometry.angle(for: lo),
                    endAngle: KnobGeometry.angle(for: hi),
                    clockwise: false)
        return path
    }
}

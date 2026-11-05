import Foundation

/// Turns raw parameter values into short, human-readable readouts.
///
/// The engine only tells us a unit string, so the formatting rules are
/// heuristics chosen to read like a hardware instrument:
///  * unitless 0...1 (or -1...1) "amount" parameters are shown as percentages;
///  * the precision follows the size of the range, so narrow ranges (0.5...2x)
///    get two decimals and wide ones (5...200 ms) none;
///  * bipolar values always carry an explicit sign so "0" reads as centre;
///  * choices show their label and switches "On"/"Off".
enum ParameterFormatter {
    static func string(for value: Float, of descriptor: ParameterDescriptor) -> String {
        let span = descriptor.maxValue - descriptor.minValue
        let sign = descriptor.isBipolar && value > 0 ? "+" : ""

        switch descriptor.kind {
        case .choice:
            if let label = descriptor.choiceLabel(for: value) { return label }
        case .toggle:
            return value >= 0.5 ? "On" : "Off"
        case .knob, .drawbar:
            break
        }
        if descriptor.isInteger {
            if descriptor.unit == "note" { return NoteName.of(Int(value.rounded())) }
            return "\(Int(value.rounded()))\(suffix(descriptor.unit))"
        }
        if descriptor.unit.isEmpty, span <= 2.0001, descriptor.maxValue <= 1.0001 {
            return "\(sign)\(Int((value * 100).rounded()))%"
        }
        if descriptor.unit == "x" {
            return String(format: "%.2f×", value)
        }
        let decimals = span <= 3 ? 2 : (span <= 60 ? 1 : 0)
        return sign + String(format: "%.\(decimals)f", value) + suffix(descriptor.unit)
    }

    /// Unit suffix with a thin space, or nothing for unitless parameters.
    private static func suffix(_ unit: String) -> String {
        unit.isEmpty ? "" : "\u{2009}\(unit)"
    }
}

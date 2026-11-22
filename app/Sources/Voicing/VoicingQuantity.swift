import Foundation

/// One quantity a key can be voiced by (level, hardness, sustain...), as the engine describes it:
/// the values it stands for at amounts -1, 0 and 1.
public struct VoicingQuantity: Identifiable, Hashable, Sendable {
    /// Index in the engine's voicing table.
    public let index: Int
    /// Stable identifier, the key in a `PatchVoicing`.
    public let id: String
    public let name: String
    /// "Output", "Hammer", "Strings" or "Action".
    public let group: String
    /// "dB", "dB/oct", "ct", "x" (a multiplier) or "" (knob units).
    public let unit: String
    public let details: String
    public let low: Double
    public let neutral: Double
    public let high: Double
    /// Geometric between the values (multipliers), else linear.
    public let isLog: Bool

    public init(index: Int, id: String, name: String, group: String, unit: String, details: String,
                low: Double, neutral: Double, high: Double, isLog: Bool) {
        self.index = index
        self.id = id
        self.name = name
        self.group = group
        self.unit = unit
        self.details = details
        self.low = low
        self.neutral = neutral
        self.high = high
        self.isLog = isLog
    }

    /// The value an amount stands for, as the engine computes it (exactly `neutral` at 0).
    public func value(at amount: Float) -> Double {
        let a = min(max(Double(amount), -1), 1)
        if a == 0 { return neutral }
        let end = a > 0 ? high : low
        return isLog ? neutral * pow(end / neutral, abs(a)) : neutral + abs(a) * (end - neutral)
    }

    /// The amount that stands for `value`, clamped to -1 ... 1.
    public func amount(for value: Double) -> Float {
        let a: Double
        if isLog {
            guard value > 0 else { return -1 }
            a = value >= neutral ? log(value / neutral) / log(high / neutral) : -log(value / neutral) / log(low / neutral)
        } else {
            a = value >= neutral ? (value - neutral) / (high - neutral) : -(value - neutral) / (low - neutral)
        }
        return Float(min(max(a, -1), 1))
    }

    /// The value as a voicer reads it: "+3.0 dB", "×1.41", "−12.0 ct", "+0.25".
    public func format(_ amount: Float) -> String {
        let v = value(at: amount)
        switch unit {
        case "x":
            return "×" + String(format: "%.2f", v)
        case "":
            return Self.signed(v, decimals: 2)
        default:
            return Self.signed(v, decimals: 1) + " " + unit
        }
    }

    private static func signed(_ value: Double, decimals: Int) -> String {
        let text = String(format: "%.\(decimals)f", abs(value))
        let zero = String(format: "%.\(decimals)f", 0.0)
        if text == zero { return zero }
        return (value > 0 ? "+" : "−") + text
    }
}

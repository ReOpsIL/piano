import Foundation
import PianoEngine

/// Static, Swift-native description of one engine parameter, read once from
/// `hk_param_get_info`. The whole parameter UI is generated from these.
struct ParameterDescriptor: Identifiable, Hashable, Sendable {
    /// Index in the C API (stable within one engine version).
    let index: Int
    /// Stable string id used for persistence and presets (e.g. "hammer_hardness").
    let id: String
    let name: String
    let group: String
    let unit: String
    let description: String
    let minValue: Float
    let maxValue: Float
    let defaultValue: Float
    let isLogarithmic: Bool
    let isInteger: Bool
    let requiresRebuild: Bool
    let isBipolar: Bool

    /// Reads every parameter description from the engine library.
    /// Entries that fail to load or have an empty id are skipped.
    static func loadAll() -> [ParameterDescriptor] {
        (0..<Int(hk_param_count())).compactMap { index in
            var info = hk_param_info()
            guard hk_param_get_info(Int32(index), &info) else { return nil }
            let id = string(info.id)
            guard !id.isEmpty, info.max_value > info.min_value else { return nil }
            return ParameterDescriptor(
                index: index,
                id: id,
                name: string(info.name),
                group: string(info.group),
                unit: string(info.unit),
                description: string(info.description),
                minValue: info.min_value,
                maxValue: info.max_value,
                defaultValue: info.default_value,
                isLogarithmic: info.flags & HK_PARAM_FLAG_LOG.rawValue != 0,
                isInteger: info.flags & HK_PARAM_FLAG_INTEGER.rawValue != 0,
                requiresRebuild: info.flags & HK_PARAM_FLAG_REBUILD.rawValue != 0,
                isBipolar: info.flags & HK_PARAM_FLAG_BIPOLAR.rawValue != 0)
        }
    }

    /// Converts a possibly-NULL static C string to a Swift string.
    private static func string(_ pointer: UnsafePointer<CChar>?) -> String {
        guard let pointer else { return "" }
        return String(cString: pointer)
    }

    // MARK: Taper

    /// Whether the log taper can be applied (needs a strictly positive range).
    private var usesLogTaper: Bool { isLogarithmic && minValue > 0 }

    /// Maps a parameter value to the knob's normalised 0...1 position.
    ///
    /// For `HK_PARAM_FLAG_LOG` parameters the position is proportional to
    /// `log(value / min) / log(max / min)`, so equal knob travel gives equal
    /// *ratios* (e.g. 0.25x → 0.5x takes as much travel as 2x → 4x) and the
    /// default 1x of a symmetric 0.25...4 range sits exactly at 12 o'clock.
    func normalized(_ value: Float) -> Double {
        let v = Double(min(max(value, minValue), maxValue))
        let lo = Double(minValue), hi = Double(maxValue)
        if usesLogTaper {
            return log(v / lo) / log(hi / lo)
        }
        return (v - lo) / (hi - lo)
    }

    /// Inverse of `normalized(_:)`, including integer snapping.
    func value(fromNormalized position: Double) -> Float {
        let p = min(max(position, 0), 1)
        let lo = Double(minValue), hi = Double(maxValue)
        var v = usesLogTaper ? lo * pow(hi / lo, p) : lo + (hi - lo) * p
        if isInteger { v = v.rounded() }
        return Float(min(max(v, lo), hi))
    }

    /// Clamps (and snaps) a value into the parameter's legal range.
    func clamped(_ value: Float) -> Float {
        guard value.isFinite else { return defaultValue }
        let v = isInteger ? value.rounded() : value
        return min(max(v, minValue), maxValue)
    }

    /// Normalised position the value arc starts from: the zero point for
    /// bipolar parameters (so "tone 0 dB" draws no arc), otherwise the minimum.
    var arcOrigin: Double {
        guard isBipolar, minValue < 0, maxValue > 0 else { return 0 }
        return normalized(0)
    }

    /// Normalised step for one scroll-wheel notch or one integer step.
    var scrollStep: Double {
        if isInteger { return 1 / Double(maxValue - minValue) }
        return 0.01
    }
}

import Foundation

/// A part's whole voicing as a patch keeps it: each voiced quantity's curve, by the engine's
/// stable quantity id. Quantities left neutral are not stored, so a patch that was never voiced
/// has an empty voicing and saves nothing.
///
/// Stored as a plain dictionary, `{"hardness": [88 amounts], ...}`. Ids the engine does not know
/// are ignored when loading, and a curve of the wrong length is padded or cut to 88 keys.
public struct PatchVoicing: Codable, Hashable, Sendable {
    public private(set) var curves: [String: [Float]]

    public init(curves: [String: [Float]] = [:]) {
        self.curves = [:]
        for (id, amounts) in curves { set(amounts, for: id) }
    }

    /// True if no key is voiced.
    public var isNeutral: Bool { curves.isEmpty }

    /// The curve of quantity `id` (neutral if it is not voiced).
    public func amounts(for id: String) -> [Float] {
        curves[id] ?? VoicingCurve.neutral
    }

    /// Replaces the curve of quantity `id`; a neutral curve is dropped.
    public mutating func set(_ amounts: [Float], for id: String) {
        let curve = VoicingCurve.normalized(amounts)
        curves[id] = VoicingCurve.isNeutral(curve) ? nil : curve
    }

    public init(from decoder: Decoder) throws {
        let container = try decoder.singleValueContainer()
        self.init(curves: try container.decode([String: [Float]].self))
    }

    public func encode(to encoder: Encoder) throws {
        var container = encoder.singleValueContainer()
        try container.encode(curves)
    }
}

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
    /// Shown only when its card is switched to advanced.
    let isAdvanced: Bool
    let isBipolar: Bool
    /// How the parameter is presented (knob, segmented choice, switch, drawbar).
    let kind: ParameterControlKind
    /// Labels for `.choice` parameters, one per integer value from `minValue`.
    let choices: [String]
    /// Instruments this parameter applies to (`1 << hk_instrument` bits).
    let instruments: UInt32
    /// Hidden parameters (e.g. "instrument") are set by presets, never shown.
    let isHidden: Bool

    /// Reads every parameter description from the engine library.
    /// Entries that fail to load, have an empty id or an empty range are skipped.
    static func loadAll() -> [ParameterDescriptor] {
        EngineHandle.parameterInfos().compactMap { index, info in
            let id = EngineHandle.string(info.id)
            guard !id.isEmpty, info.max_value > info.min_value else { return nil }
            let flags = info.flags
            func has(_ flag: hk_param_flags) -> Bool { flags & flag.rawValue != 0 }
            let kind = ParameterControlKind(flags: flags)
            let choices = EngineHandle.string(info.choices)
                .split(separator: "|", omittingEmptySubsequences: false)
                .map { $0.trimmingCharacters(in: .whitespaces) }
            return ParameterDescriptor(
                index: index,
                id: id,
                name: EngineHandle.string(info.name),
                group: EngineHandle.string(info.group),
                unit: EngineHandle.string(info.unit),
                description: EngineHandle.string(info.description),
                minValue: info.min_value,
                maxValue: info.max_value,
                defaultValue: info.default_value,
                isLogarithmic: has(HK_PARAM_FLAG_LOG),
                // Choices, switches and drawbars are stepped even when the
                // engine does not also set INTEGER (it only rounds INTEGER).
                isInteger: has(HK_PARAM_FLAG_INTEGER) || kind != .knob,
                requiresRebuild: has(HK_PARAM_FLAG_REBUILD),
                isAdvanced: has(HK_PARAM_FLAG_ADVANCED),
                isBipolar: has(HK_PARAM_FLAG_BIPOLAR),
                kind: kind == .choice && choices.count < 2 ? .knob : kind,
                choices: kind == .choice ? choices : [],
                // A zero mask would hide the parameter everywhere; treat it as
                // "all instruments" (an engine predating instrument masks).
                instruments: info.instruments == 0 ? .allInstruments : info.instruments,
                isHidden: has(HK_PARAM_FLAG_HIDDEN))
        }
    }

    /// True if the parameter should be shown for `instrument`.
    func isVisible(for instrument: Instrument) -> Bool {
        !isHidden && instrument.isIncluded(in: instruments)
    }

    /// Label of a choice value ("V1"), or nil if out of range / not a choice.
    func choiceLabel(for value: Float) -> String? {
        let index = Int((value - minValue).rounded())
        return choices.indices.contains(index) ? choices[index] : nil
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

/// The kind of control a parameter is drawn as, derived from its flags.
enum ParameterControlKind: Sendable, Hashable {
    case knob
    /// `HK_PARAM_FLAG_CHOICE`: a compact segmented control.
    case choice
    /// `HK_PARAM_FLAG_TOGGLE`: an on/off switch.
    case toggle
    /// `HK_PARAM_FLAG_DRAWBAR`: an organ drawbar (0...8).
    case drawbar

    init(flags: UInt32) {
        if flags & HK_PARAM_FLAG_DRAWBAR.rawValue != 0 {
            self = .drawbar
        } else if flags & HK_PARAM_FLAG_TOGGLE.rawValue != 0 {
            self = .toggle
        } else if flags & HK_PARAM_FLAG_CHOICE.rawValue != 0 {
            self = .choice
        } else {
            self = .knob
        }
    }
}

extension ParameterDescriptor {
    private static let sharedGroups: Set<String> = ["Tempo", "Room", "Output", "Ambience", "Surroundings"]

    /// Room, Output and Ambience belong to the whole patch, so they always live on Main.
    /// The instrument is filed under Output but is chosen per part.
    var isShared: Bool {
        Self.sharedGroups.contains(group) && id != "instrument"
    }
}

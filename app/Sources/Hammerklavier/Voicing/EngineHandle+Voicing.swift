import PianoEngine
import Voicing

/// What one key of a piano part is, physically, with its knobs and voicing (`hk_key_physics`).
struct KeyPhysics: Equatable, Sendable {
    var midi: Int
    var stringCount: Int
    var partials: Int
    var frequency: Double
    var inharmonicity: Double
    var length: Double
    var tension: Double
    var strikeRatio: Double
    var hammerMassGrams: Double
    var contactMilliseconds: Double
    var promptT60: Double
    var aftersoundT60: Double
}

/// The engine's per-key voicing calls (`hk_voicing_*`, `hk_engine_*_part_voicing`).
extension EngineHandle {
    /// The quantities a key can be voiced by, from the engine's table (fixed for the library).
    static let voicingQuantities: [VoicingQuantity] = (0..<Int(hk_voicing_count())).compactMap { index in
        var info = hk_voicing_info()
        guard hk_voicing_get_info(Int32(index), &info) else { return nil }
        return VoicingQuantity(index: index, id: string(info.id), name: string(info.name), group: string(info.group),
                               unit: string(info.unit), details: string(info.description),
                               low: Double(info.low_value), neutral: Double(info.neutral_value),
                               high: Double(info.high_value), isLog: info.flags & HK_PARAM_FLAG_LOG.rawValue != 0)
    }

    /// Sets one quantity's amounts for all 88 keys of a part. May build the part (any thread but audio).
    func setVoicing(_ index: Int, _ amounts: [Float], part: KeyboardPart) {
        let curve = VoicingCurve.normalized(amounts)
        hk_engine_set_part_voicing(pointer, part.cValue, Int32(index), curve, Int32(curve.count))
    }

    /// One quantity's amounts for all 88 keys of a part (neutral if the part is not built).
    func voicing(_ index: Int, part: KeyboardPart) -> [Float] {
        var amounts = VoicingCurve.neutral
        hk_engine_get_part_voicing(pointer, part.cValue, Int32(index), &amounts, Int32(amounts.count))
        return amounts
    }

    /// A part's whole voicing, as a patch keeps it.
    func patchVoicing(part: KeyboardPart) -> PatchVoicing {
        var result = PatchVoicing()
        for quantity in Self.voicingQuantities {
            result.set(voicing(quantity.index, part: part), for: quantity.id)
        }
        return result
    }

    /// Gives a part a whole voicing: every quantity, so one the voicing leaves out goes back to neutral.
    func setPatchVoicing(_ voicing: PatchVoicing?, part: KeyboardPart) {
        for quantity in Self.voicingQuantities {
            setVoicing(quantity.index, voicing?.amounts(for: quantity.id) ?? VoicingCurve.neutral, part: part)
        }
    }

    /// Builds one key of a part's piano and describes it. A few milliseconds: call it off the main thread.
    func describeKey(_ key: Int, part: KeyboardPart) -> KeyPhysics? {
        var info = hk_key_physics()
        guard hk_engine_describe_key(pointer, part.cValue, Int32(key), &info) else { return nil }
        return KeyPhysics(midi: Int(info.midi), stringCount: Int(info.string_count), partials: Int(info.partials),
                          frequency: Double(info.frequency_hz), inharmonicity: Double(info.inharmonicity),
                          length: Double(info.length_m), tension: Double(info.tension_n),
                          strikeRatio: Double(info.strike_ratio), hammerMassGrams: Double(info.hammer_mass_g),
                          contactMilliseconds: Double(info.contact_ms), promptT60: Double(info.prompt_t60),
                          aftersoundT60: Double(info.aftersound_t60))
    }
}

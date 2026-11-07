import PianoEngine

/// The engine's instrument families (`hk_instrument`).
///
/// The active instrument decides which parameter groups are shown, which
/// controls the pedal row offers, and how presets are badged in the library.
/// Unknown raw values (a newer engine) fall back to `.acoustic` at the call
/// sites, so an unexpected value never hides the whole UI.
enum Instrument: Int, CaseIterable, Identifiable, Sendable {
    case acoustic = 0
    case electric = 1
    case organ = 2
    case synth = 3
    case particles = 4
    case modal = 5
    case guitar = 6
    case drums = 7

    var id: Int { rawValue }

    /// Creates an instrument from the C enum value, or nil if it is unknown.
    init?(engineValue: Int32) {
        self.init(rawValue: Int(engineValue))
    }

    /// The bit this instrument occupies in `hk_param_info.instruments` /
    /// `hk_group_info.instruments` masks.
    var maskBit: UInt32 { 1 << UInt32(rawValue) }

    /// True if `mask` (a `1 << hk_instrument` bit set) includes this instrument.
    func isIncluded(in mask: UInt32) -> Bool { mask & maskBit != 0 }

    /// Short label for chips and badges.
    var title: String {
        switch self {
        case .acoustic: "Acoustic"
        case .electric: "Electric"
        case .organ: "Organ"
        case .synth: "Synth"
        case .particles: "Particles"
        case .modal: "Mallets"
        case .guitar: "Guitar"
        case .drums: "Drums"
        }
    }

    /// SF Symbol used as the small instrument glyph (header pill, badges).
    /// `slider.vertical.3` doubles as a picture of drawbars.
    var symbol: String {
        switch self {
        case .acoustic: "pianokeys"
        case .electric: "bolt.fill"
        case .organ: "slider.vertical.3"
        case .synth: "waveform"
        case .particles: "sparkles"
        case .modal: "tuningfork"
        case .guitar: "guitars"
        case .drums: "metronome"
        }
    }
}

extension UInt32 {
    /// Mask with every known instrument set (`HK_INSTRUMENT_MASK_ALL`).
    static let allInstruments = UInt32(HK_INSTRUMENT_MASK_ALL)
}

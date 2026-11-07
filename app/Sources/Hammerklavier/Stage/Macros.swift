import Foundation

/// One knob a macro moves. `amount` is how far along the knob's own range it travels between the
/// centre of the macro and either end, negative to turn it the other way.
struct MacroTarget: Codable, Sendable, Hashable {
    var id: String
    var amount: Double

    /// The travel of a new connection: a quarter of the knob's range each way.
    static let defaultAmount = 0.25
}

/// A slider that moves several knobs together, named by the player for what it does.
struct MacroDefinition: Codable, Sendable, Hashable {
    var name: String
    var help: String = ""
    var targets: [MacroTarget]

    static func empty(_ number: Int) -> MacroDefinition {
        MacroDefinition(name: "Macro \(number)", targets: [])
    }
}

/// Which page and which of its four sliders.
struct MacroSlot: Hashable, Sendable {
    let page: ParameterPage
    let index: Int
}

/// The sliders of one instrument: four on each of its sound pages, keyed by page name.
/// Each slider may only connect to knobs on its own page, so the connections can be seen.
struct MacroBanks: Codable, Sendable, Hashable {
    var pages: [String: [MacroDefinition]]

    subscript(page: ParameterPage) -> [MacroDefinition] {
        get {
            let bank = pages[page.rawValue] ?? []
            return (0..<MacroLibrary.count).map { bank.indices.contains($0) ? bank[$0] : .empty($0 + 1) }
        }
        set { pages[page.rawValue] = newValue }
    }
}

/// A named set of sliders, saved by the player: the connections, the names, and where each
/// slider stood. Loading one moves the knobs of the current patch by those positions, so the same
/// set works on any patch of its instrument.
struct MacroSet: Codable, Sendable, Hashable, Identifiable {
    var name: String
    /// `Instrument.rawValue`: a set's knobs belong to one instrument.
    var instrument: Int
    var banks: MacroBanks
    /// Slider positions by page name, 0...1 with 0.5 the patch as it is.
    var positions: [String: [Float]]

    var id: String { "\(instrument)/\(name)" }
}

/// Everything about macros that outlives a patch, saved in `MacroSets.json`.
struct MacroSetState: Codable, Sendable {
    var sets: [MacroSet] = []
    /// The sliders in use for each instrument (by raw value), edits included.
    var working: [Int: MacroBanks] = [:]
    /// The name of the set last loaded or saved for each instrument; absent for Default.
    var active: [Int: String] = [:]
}

/// The four sliders of each sound page. The centre of a slider is the patch as it was saved, so a
/// macro is an offset from any sound rather than a setting of its own, and works on every patch
/// with nothing to set up. These are each instrument's Default set; the player can rename them,
/// connect them to other knobs, and save sets of their own.
///
/// Controls that rebuild the acoustic model are left out: a macro has to answer while you play.
enum MacroLibrary {
    static let count = 4

    /// The pages that carry sliders: the sound, its body or modulation, and the effects.
    static func pages(for instrument: Instrument) -> [ParameterPage] {
        ParameterPage.available(for: instrument).filter(\.showsMacros)
    }

    static func defaultBanks(for instrument: Instrument) -> MacroBanks {
        var banks = MacroBanks(pages: [:])
        for page in pages(for: instrument) {
            let bank = defaults(for: instrument, page: page)
            banks[page] = (0..<count).map { bank.indices.contains($0) ? bank[$0] : .empty($0 + 1) }
        }
        return banks
    }

    private static func macro(_ name: String, _ help: String, _ targets: (String, Double)...) -> MacroDefinition {
        MacroDefinition(name: name, help: help, targets: targets.map { MacroTarget(id: $0.0, amount: $0.1) })
    }

    private static func defaults(for instrument: Instrument, page: ParameterPage) -> [MacroDefinition] {
        switch page {
        case .effects:
            [macro("Space", "From dry and close to far away in the room.", ("reverb_mix", 0.35), ("reverb_size", 0.2)),
             macro("Width", "From narrow to wide across the stereo field.", ("stereo_width", 0.4)),
             macro("Bright", "From dark to bright, after everything else.", ("tone", 0.3)),
             macro("Echo", "More echo, and more repeats of it.", ("fx_delay", 0.4), ("fx_delay_feedback", 0.2))]
        case .body:
            [macro("Body", "How much of the board and the wooden box you hear.", ("case_level", 0.4), ("sympathetic", 0.25)),
             macro("Board", "The weight of the soundboard under the note.", ("soundboard_body", 0.35)),
             macro("Distance", "From close to the strings to across the room.", ("mic_distance", 0.4)),
             macro("Wood", "How long and how warm the case rings.", ("case_ring", 0.3), ("case_wood", 0.3))]
        case .motion:
            [macro("Movement", "The LFO, on the filter and the pitch.", ("synth_lfo_filter", 0.3), ("synth_vibrato", 0.2)),
             macro("Speed", "How fast the LFO moves.", ("synth_lfo_rate", 0.3)),
             macro("Glide", "How far notes slide into each other.", ("synth_glide", 0.4)),
             macro("Spread", "Voices across the stereo field, and a little drift.", ("synth_pan_spread", 0.4), ("synth_vintage", 0.2))]
        default:
            soundDefaults(for: instrument)
        }
    }

    private static func soundDefaults(for instrument: Instrument) -> [MacroDefinition] {
        switch instrument {
        case .acoustic:
            [macro("Tone", "Softer felt and a darker sound, or harder and brighter.", ("hammer_hardness", 0.35), ("hammer_hardening", 0.15)),
             macro("Weight", "Lighter, quicker hammers or heavier, rounder ones.", ("hammer_mass", 0.3)),
             macro("Dampers", "How firmly the dampers stop a released note.", ("damper_strength", 0.35), ("damper_time", -0.2)),
             macro("Mechanics", "The sound of the action: thumps and knocks.", ("mechanical_noise", 0.4), ("hammer_knock", 0.3))]
        case .electric:
            [macro("Tone", "A softer tip and less treble, or a harder, brighter bark.", ("ep_treble", 0.3), ("ep_hardness", 0.3)),
             macro("Drive", "How hard the amplifier is pushed.", ("ep_drive", 0.5)),
             macro("Movement", "The tremolo.", ("ep_tremolo_depth", 0.5)),
             macro("Bell", "The bell of the tine against its body.", ("ep_bell", 0.35), ("ep_decay", 0.15))]
        case .organ:
            [macro("Tone", "From round to cutting.", ("organ_tone", 0.4)),
             macro("Drive", "How hard the preamp is pushed.", ("organ_drive", 0.5)),
             macro("Movement", "How much of the rotary speaker you hear.", ("rotary_mix", 0.4)),
             macro("Click", "Key click and leakage, the old-console grit.", ("key_click", 0.4), ("leakage", 0.3))]
        case .synth:
            [macro("Tone", "Closes or opens the filter.", ("synth_cutoff", 0.3), ("synth_resonance", 0.12)),
             macro("Shape", "From tight and short to slow and long.", ("synth_attack", 0.3), ("synth_release", 0.3)),
             macro("Thickness", "Detune and unison.", ("synth_detune", 0.3), ("synth_unison", 0.3)),
             macro("Drive", "The filter pushed harder.", ("synth_drive", 0.4))]
        case .particles:
            [macro("Density", "From separate glints to a solid texture.", ("particle_density", 0.3)),
             macro("Shimmer", "How often grains jump up an octave or two.", ("particle_shimmer", 0.4)),
             macro("Scatter", "How far the grains spread, in pitch and across the room.", ("particle_spread", 0.3), ("particle_scatter", 0.3)),
             macro("Bloom", "How slowly each grain swells and fades.", ("particle_bloom", 0.3), ("particle_fade", 0.3))]
        case .drums:
            [macro("Hardness", "From soft felt and wood to hard plastic.", ("drum_hardness", 0.4)),
             macro("Ring", "How long the drums and cymbals ring.", ("drum_ring", 0.3)),
             macro("Pitch", "How tight the heads are.", ("drum_tune", 0.3)),
             macro("Cymbals", "The cymbals against the drums.", ("drum_cymbal_level", 0.3))]
        case .guitar:
            [macro("Tone", "From soft flesh near the neck to a sharp nail by the bridge.", ("guitar_touch", 0.3), ("guitar_position", -0.25)),
             macro("Ring", "How long the strings ring.", ("guitar_decay", 0.3)),
             macro("Body", "More of the wooden box, against the bare strings.", ("guitar_body", 0.3), ("guitar_resonance", 0.3)),
             macro("Air", "The room around the guitar, and the mic further off.", ("guitar_air", 0.3), ("guitar_mic", 0.2))]
        case .modal:
            [macro("Tone", "From a soft mallet to a hard one.", ("modal_hardness", 0.35)),
             macro("Ring", "How long the notes ring.", ("modal_decay", 0.3)),
             macro("Movement", "The turning discs of a vibraphone.", ("modal_tremolo", 0.5)),
             macro("Resonator", "How much the tubes under the bars sing.", ("modal_body", 0.35))]
        }
    }
}

/// Where a macro drag began. Starting from a snapshot means a parameter that hits the end of its
/// range comes back as the macro returns, instead of having lost the overshoot.
struct MacroDrag {
    let slot: MacroSlot
    let startPosition: Float
    let start: [(parameter: ParameterState, position: Double, amount: Double)]
}

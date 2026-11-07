import Foundation

/// One parameter a macro moves. `amount` is how far along the control's own range it travels
/// between the centre of the macro and either end.
struct MacroTarget: Sendable {
    let id: String
    let amount: Double
}

/// A knob that matters: several parameters moved together, named for what you hear.
struct MacroDefinition: Sendable {
    let name: String
    let help: String
    let targets: [MacroTarget]
}

/// The four macros of each instrument. The centre of a macro is the patch as it was saved, so a
/// macro is an offset from any sound rather than a setting of its own, and works on every patch
/// with nothing to set up. Each instrument's fourth is Space, which works the same everywhere.
///
/// Controls that rebuild the acoustic model are left out: a macro has to answer while you play.
enum MacroLibrary {
    static let count = 4

    private static let space = MacroDefinition(
        name: "Space", help: "From dry and close to far away in the room.",
        targets: [MacroTarget(id: "reverb_mix", amount: 0.35), MacroTarget(id: "reverb_size", amount: 0.2)])

    static func macros(for instrument: Instrument) -> [MacroDefinition] {
        switch instrument {
        case .acoustic:
            [MacroDefinition(name: "Tone", help: "Softer felt and a darker sound, or harder and brighter.",
                             targets: [MacroTarget(id: "hammer_hardness", amount: 0.35), MacroTarget(id: "tone", amount: 0.15)]),
             MacroDefinition(name: "Body", help: "How much of the board and the wooden box you hear.",
                             targets: [MacroTarget(id: "case_level", amount: 0.4), MacroTarget(id: "sympathetic", amount: 0.25)]),
             MacroDefinition(name: "Width", help: "From narrow to wide across the stereo field.",
                             targets: [MacroTarget(id: "stereo_width", amount: 0.4)]),
             space]
        case .electric:
            [MacroDefinition(name: "Tone", help: "A softer tip and less treble, or a harder, brighter bark.",
                             targets: [MacroTarget(id: "ep_treble", amount: 0.3), MacroTarget(id: "ep_hardness", amount: 0.3)]),
             MacroDefinition(name: "Drive", help: "How hard the amplifier is pushed.",
                             targets: [MacroTarget(id: "ep_drive", amount: 0.5)]),
             MacroDefinition(name: "Movement", help: "Tremolo and chorus.",
                             targets: [MacroTarget(id: "ep_tremolo_depth", amount: 0.5), MacroTarget(id: "fx_chorus", amount: 0.4)]),
             space]
        case .organ:
            [MacroDefinition(name: "Tone", help: "From round to cutting.",
                             targets: [MacroTarget(id: "organ_tone", amount: 0.4)]),
             MacroDefinition(name: "Drive", help: "How hard the preamp is pushed.",
                             targets: [MacroTarget(id: "organ_drive", amount: 0.5)]),
             MacroDefinition(name: "Movement", help: "How much of the rotary speaker you hear.",
                             targets: [MacroTarget(id: "rotary_mix", amount: 0.4)]),
             space]
        case .synth:
            [MacroDefinition(name: "Tone", help: "Closes or opens the filter.",
                             targets: [MacroTarget(id: "synth_cutoff", amount: 0.3), MacroTarget(id: "synth_resonance", amount: 0.12)]),
             MacroDefinition(name: "Shape", help: "From tight and short to slow and long.",
                             targets: [MacroTarget(id: "synth_attack", amount: 0.3), MacroTarget(id: "synth_release", amount: 0.3)]),
             MacroDefinition(name: "Movement", help: "The LFO, on the filter and the pitch.",
                             targets: [MacroTarget(id: "synth_lfo_filter", amount: 0.3), MacroTarget(id: "synth_vibrato", amount: 0.2)]),
             space]
        case .particles:
            [MacroDefinition(name: "Density", help: "From separate glints to a solid texture.",
                             targets: [MacroTarget(id: "particle_density", amount: 0.3)]),
             MacroDefinition(name: "Shimmer", help: "How often grains jump up an octave or two.",
                             targets: [MacroTarget(id: "particle_shimmer", amount: 0.4)]),
             MacroDefinition(name: "Scatter", help: "How far the grains spread, in pitch and across the room.",
                             targets: [MacroTarget(id: "particle_spread", amount: 0.3), MacroTarget(id: "particle_scatter", amount: 0.3)]),
             space]
        case .drums:
            [MacroDefinition(name: "Hardness", help: "From soft felt and wood to hard plastic.",
                             targets: [MacroTarget(id: "drum_hardness", amount: 0.4)]),
             MacroDefinition(name: "Ring", help: "How long the drums and cymbals ring.",
                             targets: [MacroTarget(id: "drum_ring", amount: 0.3)]),
             MacroDefinition(name: "Pitch", help: "How tight the heads are.",
                             targets: [MacroTarget(id: "drum_tune", amount: 0.3)]),
             space]
        case .guitar:
            [MacroDefinition(name: "Tone", help: "From soft flesh near the neck to a sharp nail by the bridge.",
                             targets: [MacroTarget(id: "guitar_touch", amount: 0.3), MacroTarget(id: "guitar_position", amount: -0.25)]),
             MacroDefinition(name: "Ring", help: "How long the strings ring.",
                             targets: [MacroTarget(id: "guitar_decay", amount: 0.3)]),
             MacroDefinition(name: "Body", help: "More of the wooden box, against the bare strings.",
                             targets: [MacroTarget(id: "guitar_body", amount: 0.3), MacroTarget(id: "guitar_resonance", amount: 0.3)]),
             space]
        case .modal:
            [MacroDefinition(name: "Tone", help: "From a soft mallet to a hard one.",
                             targets: [MacroTarget(id: "modal_hardness", amount: 0.35)]),
             MacroDefinition(name: "Ring", help: "How long the notes ring.",
                             targets: [MacroTarget(id: "modal_decay", amount: 0.3)]),
             MacroDefinition(name: "Movement", help: "The turning discs of a vibraphone.",
                             targets: [MacroTarget(id: "modal_tremolo", amount: 0.5)]),
             space]
        }
    }
}

/// Where a macro drag began. Starting from a snapshot means a parameter that hits the end of its
/// range comes back as the macro returns, instead of having lost the overshoot.
struct MacroDrag {
    let startPosition: Float
    let start: [(parameter: ParameterState, position: Double, amount: Double)]
}

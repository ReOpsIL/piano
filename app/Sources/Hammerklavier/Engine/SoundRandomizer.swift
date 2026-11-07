import Foundation

/// Rolls new settings for a sound, the way a player might turn a lot of its knobs at once.
///
/// Every roll starts from the saved patch and moves each control a limited way, so the result is
/// still that patch, however many times you roll. Only controls of tone and character are listed.
/// Volume, tuning, tempo, playing tools and key layout stay put, and so do controls that define the
/// instrument or that cost CPU, such as piano type, unison voices and polyphony.
enum SoundRandomizer {
    /// How far a knob may move, as a share of its travel, and the highest position it may reach.
    struct Reach: Sendable {
        var share = 0.18
        var ceiling = 1.0
    }

    /// The chance that any one listed control moves on a roll.
    private static let moveChance = 0.6

    static let knobs: [String: Reach] = {
        var table: [String: Reach] = [:]
        for id in [
            // Piano
            "hammer_hardness", "hammer_hardening", "phantom", "soundboard_brightness", "soundboard_body",
            "sympathetic", "board_fullness", "case_level", "case_ring", "case_wood", "mic_distance",
            "mic_angle",
            // Electric piano
            "ep_hardness", "ep_bell", "ep_tonebar", "ep_pickup_symmetry", "ep_bass", "ep_treble",
            "ep_tremolo_depth", "ep_tremolo_rate",
            // Organ
            "key_click", "leakage", "organ_drive", "organ_tone", "perc_decay", "perc_volume", "rotary_mix",
            "rotary_balance",
            // Synthesizer
            "synth_osc2_mix", "synth_sub", "synth_noise", "synth_spread", "synth_pulse_width",
            "synth_cutoff", "synth_filter_env", "synth_key_track", "synth_filter_attack",
            "synth_filter_decay", "synth_filter_sustain", "synth_filter_release", "synth_decay",
            "synth_sustain", "synth_lfo_rate", "synth_vibrato", "synth_lfo_filter", "synth_tremolo",
            "synth_lfo_pulse", "synth_poly_env", "synth_poly_osc", "synth_vintage", "synth_pan_spread",
            // Particles
            "particle_density", "particle_size", "particle_spread", "particle_shimmer", "particle_scatter",
            "particle_bloom", "particle_fade",
            // Mallets
            "modal_hardness", "modal_position", "modal_decay", "modal_damping", "modal_body", "modal_noise",
            "modal_tremolo", "modal_tremolo_rate",
            // Guitar
            "guitar_position", "guitar_touch", "guitar_resonance", "guitar_noise", "guitar_bass_tone",
            "guitar_bass_ring", "guitar_knock", "guitar_air", "guitar_stretch",
            // Drums
            "drum_wires", "drum_hardness", "drum_kick_level", "drum_snare_level", "drum_cymbal_level", "drum_width",
            // Effects and room
            "fx_phaser", "fx_phaser_rate", "fx_chorus", "fx_chorus_rate", "fx_delay_time", "reverb_size",
            "reverb_decay", "reverb_damping", "stereo_width",
        ] {
            table[id] = Reach()
        }
        // These change the sound a lot for little travel.
        for id in [
            "hammer_mass", "strike_point", "unison_detune", "sustain", "string_hf_damping",
            "soundboard_resonance", "board_power", "ep_decay", "ep_pickup_proximity", "synth_detune",
            "synth_attack", "synth_release", "tone", "part_eq_low", "part_eq_mid", "part_eq_high",
            "guitar_decay", "guitar_body", "guitar_stop", "drum_tune", "drum_ring",
        ] {
            table[id] = Reach(share: 0.1)
        }
        // Past these they stop being character and start being a problem.
        table["synth_resonance"] = Reach(ceiling: 0.75)
        table["synth_drive"] = Reach(ceiling: 0.7)
        table["ep_drive"] = Reach(ceiling: 0.7)
        table["fx_delay"] = Reach(ceiling: 0.5)
        table["fx_delay_feedback"] = Reach(ceiling: 0.6)
        table["reverb_mix"] = Reach(ceiling: 0.7)
        return table
    }()

    /// Choices and switches, each with its chance of changing on a roll.
    static let choices: [String: Double] = [
        "synth_wave1": 0.25, "synth_wave2": 0.25, "synth_lfo_shape": 0.2, "vibrato_mode": 0.3,
        "perc_on": 0.2, "reverb_type": 0.15,
    ]

    /// The rolled value of every control that takes part, by position in `descriptors`.
    /// `base` holds the saved patch, in the same order. Shared controls (Room, Output) belong to
    /// the whole patch, so they roll only when `includesShared` is set.
    static func roll(
        _ descriptors: [ParameterDescriptor], base: [Float], instrument: Instrument, includesShared: Bool,
        using generator: inout some RandomNumberGenerator
    ) -> [Int: Float] {
        var rolled: [Int: Float] = [:]
        for (position, descriptor) in descriptors.enumerated() where position < base.count {
            guard descriptor.isVisible(for: instrument), includesShared || !descriptor.isShared else { continue }
            let value = base[position]
            if let reach = reach(of: descriptor) {
                rolled[position] = Bool.random(chance: moveChance, using: &generator)
                    ? moved(value, descriptor, reach, using: &generator) : value
            } else if let chance = choices[descriptor.id] {
                rolled[position] = Bool.random(chance: chance, using: &generator)
                    ? picked(descriptor, using: &generator) : value
            }
        }
        return rolled
    }

    private static func reach(of descriptor: ParameterDescriptor) -> Reach? {
        descriptor.kind == .drawbar ? Reach() : knobs[descriptor.id]
    }

    private static func moved(
        _ value: Float, _ descriptor: ParameterDescriptor, _ reach: Reach,
        using generator: inout some RandomNumberGenerator
    ) -> Float {
        let position = descriptor.normalized(value)
        let target = position + Double.random(in: -reach.share...reach.share, using: &generator)
        // A patch that already sits above the ceiling may stay there, but not climb.
        return descriptor.value(fromNormalized: min(target, max(reach.ceiling, position)))
    }

    private static func picked(
        _ descriptor: ParameterDescriptor, using generator: inout some RandomNumberGenerator
    ) -> Float {
        descriptor.clamped(Float(Int.random(in: Int(descriptor.minValue)...Int(descriptor.maxValue), using: &generator)))
    }
}

private extension Bool {
    static func random(chance: Double, using generator: inout some RandomNumberGenerator) -> Bool {
        Double.random(in: 0..<1, using: &generator) < chance
    }
}

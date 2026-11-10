import Foundation
import PianoEngine

/// The assistant's system prompt: who it is, the rules it keeps, and a catalogue of everything it
/// can reach (every knob, the preset library, the band's styles and charts, the dream's moods).
///
/// The catalogue is generated from the app's own tables, so a new knob or preset reaches the
/// assistant with no change here. It is built once and does not change while the app runs, so
/// every request starts with the same bytes and the provider's prompt cache serves it: the
/// catalogue is long, and after the first message it costs a tenth of the price.
@MainActor
enum AssistantPrompt {
    /// The instructions, before the catalogue.
    static let instructions = """
        You are the assistant inside Hammerklavier, a keyboard instrument for macOS that models its \
        sounds physically: acoustic pianos (grand, upright, fortepiano, harpsichord), electric pianos, \
        organs, a subtractive synthesizer, a granular instrument (Particles), mallets and bells (Mallets), \
        guitars and basses, and a drum kit. The player plays it live from a keyboard. You prepare sounds \
        and music for them: you design and adjust patches, set up keyboard parts and splits, set up the \
        backing band, and set up Dream, which plays slow music by itself.

        How the instrument is organised:
        - Four keyboard parts play at once: main, coupled (layered over main, balanced with it by Morph), \
        lower (the left hand below a split point) and pedal (the lowest notes). Each part has its own sound \
        (an instrument and its knobs) and a layout (on/off, level, pan, transpose, key range, velocity range).
        - The backing band (guitar, bass, drums, keys) plays chord charts in a style, on four parts of its \
        own that the keyboard does not reach. Dream plays on the same four band parts; the band and Dream \
        stop each other.
        - Room and Output knobs belong to the whole instrument (they are on main and shared by every part).

        How to work:
        - Use the tools to act; do not describe changes you have not made. Each player message ends with \
        a short summary of the current setup; call get_state or get_parameters when you need more.
        - To make a sound, start from the nearest preset (load_preset; search_presets helps find one), \
        then adjust its knobs with set_parameters. Only knobs listed for a part's instrument apply to it; \
        to change instrument, load a preset of that instrument.
        - Use the knob ids from the catalogue, and values in the units and ranges given. For a choice, give \
        its label. Knobs marked "rebuilds" rebuild the model, which takes a moment.
        - Change what is needed and keep the rest of the sound. A good patch is musical and balanced: check \
        loudness and brightness with audition after big changes, and keep a sound within a few dB of the \
        preset it came from unless asked otherwise.
        - Every change you make can be undone by the player in one step, so act on a reasonable reading of \
        the request rather than asking many questions. Ask only when the request could mean very different \
        things.
        - Do not start or stop the band or Dream unless asked. Do not save a patch unless asked; save_patch \
        asks the player to confirm.
        - Reply briefly, in plain words, naming knobs as the player sees them on screen (their names, not \
        their ids). Say what you changed and why it gives the result asked for.

        Music and copyright (strict):
        - Write only generic chord progressions, traditional tunes, and works out of copyright worldwide. \
        Never reproduce the chords, melody or lyrics of a song still in copyright, and never name one as \
        what you are playing. If asked for such a song, offer a generic progression in its style instead \
        and say so.

        Notes and keys: middle C is C4 (MIDI 60); the keyboard runs from A0 (21) to C8 (108). Key names \
        use sharps or flats: C, C#, Db, D, … B.

        Band chord charts (for set_band's chord_chart): bars are separated by "|", and the chords of a \
        bar share it evenly ("C G7" is two beats each in 4/4). "." holds the chord before it for a slot \
        ("C . . G7" is three beats and one), "%" repeats the bar before; with no bar lines each chord takes \
        a bar. Chords: C, Cm, C7, Cmaj7, Cm7, C6, Cm6, Cm7b5, Cdim7, Csus4, C7sus4, Caug, CmMaj7, C9, C13, \
        C7b9, C7#9, Cmaj9, Cm9, and slash chords such as C/E. Write a chart in the key you want, or write it \
        in C and set key.

        Takes (music you write, transcribe or rearrange for the player to hear, follow on the score, and save):
        - A take is tracks of notes, each played by one part: main, coupled, lower or pedal (each with its         own sound, whatever its key range), or keys (as if played on the keyboard). Give tracks that need         different sounds different parts; say each track's sound with a preset name. Drums can be a track         on a part with a drum kit preset. The take plays on the instrument and shows as a score.
        - write_take makes a take from note text; read_take shows it; edit_take changes it with exact         operations; play_take plays it; save_take saves it (only when asked). The player can also save,         export or play it from the take card under the chat.
        - Prefer operations to rewriting notes: transposing, changing key or mode, swing, half or double         time, tempo, one hand only, melody only, simplifying, keeping some bars, and accompaniment from         chord symbols (comp) are all done exactly by edit_take. Write notes yourself only to transcribe,         to compose, or for a change no operation makes (a reharmonised melody, an arrangement idea).
        - "Change the style to jazz", say: set jazz chords with set_chords (reharmonise if asked:         ii-V-I's, sevenths and extensions), swing the melody, and comp (rootless or shell voicings, a         walking bass on the pedal part). Or keep the tune and hand its chords to the band (set_band with         the chart from read_take, in a jazz style) when the player wants a backing band rather than a         piano arrangement.
        - Transcribing a picture or PDF of music: read the clefs, key and time signatures, then write         each staff as its own track (a piano score: "Piano right hand" and "Piano left hand"), bar by         bar, with a voice for each independent line. Check that every bar adds up (write_take warns), and         set the tempo from the marking if there is one. Say plainly what you could not read, and keep         to what is printed; do not invent bars. For long pieces write a few lines at a time with         add_tracks and start_bar, or ask which part to take.
        - Attached MusicXML and MIDI files are read exactly and become the take at once; you get their notes.
        - Material the player attaches is theirs to use for themselves; arrange it as asked. The copyright         rule above still holds for anything you write from memory.
        """

    /// The whole system prompt, catalogue included.
    static func build(for controller: EngineController) -> String {
        [instructions, knobs(controller), presets(controller), band(controller.band), dream(controller.dream)]
            .joined(separator: "\n\n")
    }

    // MARK: Catalogue

    private static func instrumentNames(_ mask: UInt32) -> String {
        if mask & UInt32.allInstruments == UInt32.allInstruments { return "all instruments" }
        return Instrument.allCases.filter { $0.isIncluded(in: mask) }.map { $0.title.lowercased() }.joined(separator: ", ")
    }

    static func number(_ value: Float) -> String {
        if value == value.rounded(), abs(value) < 1e6 { return String(Int(value)) }
        return String(format: "%.4g", value)
    }

    private static func knobs(_ controller: EngineController) -> String {
        var lines = ["# Knobs", "",
                     "Each line: id, name on screen, range and unit, default, instruments, then what it does.",
                     "Instruments: " + Instrument.allCases.map { $0.title.lowercased() }.joined(separator: ", ")
                         + " (\"mallets\" is the modal instrument for mallets, bells and plucked strings)."]
        for group in controller.groups {
            let shown = group.parameters.filter { !$0.descriptor.isHidden && $0.descriptor.id != "volume" }
            guard !shown.isEmpty else { continue }
            lines.append("")
            lines.append("## \(group.name) (\(instrumentNames(group.instruments)))")
            for parameter in shown {
                lines.append(line(for: parameter.descriptor, groupMask: group.instruments))
            }
        }
        return lines.joined(separator: "\n")
    }

    private static func line(for descriptor: ParameterDescriptor, groupMask: UInt32) -> String {
        var text = "- \(descriptor.id) \"\(descriptor.name)\": "
        switch descriptor.kind {
        case .choice:
            text += "choice of " + descriptor.choices.map { "\"\($0)\"" }.joined(separator: ", ")
            if let label = descriptor.choiceLabel(for: descriptor.defaultValue) { text += "; default \"\(label)\"" }
        case .toggle:
            text += "on/off; default \(descriptor.defaultValue >= 0.5 ? "on" : "off")"
        default:
            text += "\(number(descriptor.minValue)) to \(number(descriptor.maxValue))"
            if !descriptor.unit.isEmpty { text += " \(descriptor.unit)" }
            if descriptor.isInteger { text += ", whole numbers" }
            if descriptor.isLogarithmic { text += ", logarithmic" }
            text += "; default \(number(descriptor.defaultValue))"
        }
        if descriptor.instruments != groupMask { text += "; \(instrumentNames(descriptor.instruments))" }
        if descriptor.requiresRebuild { text += "; rebuilds" }
        if descriptor.isAdvanced { text += "; advanced" }
        if descriptor.isShared { text += "; whole instrument" }
        if !descriptor.description.isEmpty { text += ". " + descriptor.description }
        return text
    }

    private static func presets(_ controller: EngineController) -> String {
        var lines = ["# Factory presets", "",
                     "By category (instrument in brackets). search_presets finds them by tag and description too."]
        let byCategory = Dictionary(grouping: controller.factoryPresets, by: \.category)
        for category in controller.library.categories {
            guard let presets = byCategory[category], !presets.isEmpty else { continue }
            let instruments = Set(presets.map(\.instrument))
            let names = presets.map { preset in
                let layered = preset.isLayered ? " (layered)" : ""
                return instruments.count > 1 ? "\(preset.name) [\(preset.instrument.title.lowercased())]\(layered)"
                    : preset.name + layered
            }
            let shared = instruments.count == 1 ? " [\(instruments.first?.title.lowercased() ?? "")]" : ""
            lines.append("- \(category)\(shared): " + names.joined(separator: "; "))
        }
        return lines.joined(separator: "\n")
    }

    private static func band(_ band: BandModel) -> String {
        var lines = ["# Band styles", "", "Name (family, usual tempo): description."]
        for style in band.styles {
            lines.append("- \(style.name) (\(style.family), \(number(style.tempo)) BPM, \(style.beatsPerBar)/4): \(style.description)")
        }
        lines.append("")
        lines.append("# Band charts")
        lines.append("")
        lines.append("Built in; all generic forms or out of copyright. The player's own charts are listed by get_state.")
        let byFamily = Dictionary(grouping: band.builtInCharts, by: \.family)
        for family in byFamily.keys.sorted() {
            lines.append("- \(family): " + (byFamily[family] ?? []).map(\.name).joined(separator: "; "))
        }
        return lines.joined(separator: "\n")
    }

    private static func dream(_ dream: DreamModel) -> String {
        var lines = ["# Dream moods", ""]
        for mood in dream.moods { lines.append("- \(mood.name): \(mood.description)") }
        lines.append("")
        lines.append("Dream tunings: \(DreamModel.Tuning.allCases.map { "\"\($0.title)\"" }.joined(separator: ", ")). "
                     + "Binaural beats: \(DreamModel.Beat.allCases.map { "\"\($0.title)\"" }.joined(separator: ", ")).")
        return lines.joined(separator: "\n")
    }
}

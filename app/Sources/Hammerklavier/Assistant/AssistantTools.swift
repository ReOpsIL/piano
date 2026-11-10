import AssistantKit
import Foundation
import PianoEngine

/// What a tool did: the result for the model, and a line for the chat.
struct ToolOutcome: Sendable {
    /// JSON text the model reads.
    var result: String
    /// One line for the player: "Main: Hardness 1 → 0.6".
    var summary: String
    var isError = false
    /// True if the setup changed (so the turn can be undone).
    var changedSetup = false

    static func failure(_ message: String) -> ToolOutcome {
        ToolOutcome(result: (["error": .string(message)] as JSONValue).jsonText, summary: message, isError: true)
    }
}

/// The assistant's tools: their definitions for the model, and the code that carries them out.
///
/// Every tool goes through the same controller calls as the controls on screen. Arguments are
/// checked here, whatever the model sends: a name that does not exist comes back as an error with
/// the nearest matches, and a value outside its range is clamped and reported, so the model can
/// correct itself on the next round.
@MainActor
final class AssistantTools {
    private weak var controller: EngineController?
    /// Asks the player to confirm something the assistant cannot take back alone (saving a patch).
    var confirm: (_ question: String, _ detail: String) async -> Bool = { _, _ in false }

    init(controller: EngineController) {
        self.controller = controller
    }

    // MARK: Definitions

    private static let partNames = KeyboardPart.displayOrder.map { "\($0)" }
    private static let partArgument: JSONValue = [
        "type": "string", "enum": .array(partNames.map(JSONValue.string)),
        "description": "Keyboard part: main, coupled (layered over main), lower (left hand below the split) or pedal.",
    ]

    private static func object(_ properties: [String: JSONValue], required: [String] = []) -> JSONValue {
        ["type": "object", "properties": .object(properties),
         "required": .array(required.map(JSONValue.string)), "additionalProperties": false]
    }

    /// Every tool, the takes' last (`AssistantTools+Takes`).
    static let definitions: [ToolDefinition] = setupDefinitions + takeDefinitions

    private static let setupDefinitions: [ToolDefinition] = [
        ToolDefinition(
            name: "get_state",
            description: "The whole setup: each part's sound, instrument and layout, Morph, the band and Dream, and the player's own band charts.",
            parameters: object([:])),
        ToolDefinition(
            name: "get_parameters",
            description: "Current knob values of a part's sound (only the knobs of its instrument), and which differ from the preset it was loaded from.",
            parameters: object([
                "part": partArgument,
                "ids": ["type": "array", "items": ["type": "string"],
                        "description": "Only these knob ids. Leave out for all of the part's knobs."],
            ], required: ["part"])),
        ToolDefinition(
            name: "set_parameters",
            description: "Changes knobs of a part's sound. Values are in the units and ranges of the catalogue; for a choice give its label, for a switch true or false. Out-of-range values are clamped and reported.",
            parameters: object([
                "part": partArgument,
                "changes": ["type": "array", "minItems": 1,
                            "items": object([
                                "id": ["type": "string", "description": "Knob id from the catalogue."],
                                "value": ["type": ["number", "string", "boolean"],
                                          "description": "New value: a number, a choice label, or true/false for a switch."],
                            ], required: ["id", "value"])],
            ], required: ["part", "changes"])),
        ToolDefinition(
            name: "search_presets",
            description: "Finds presets by words in their name, category, tags and description, best matches first.",
            parameters: object([
                "query": ["type": "string", "description": "Words describing the sound, e.g. \"warm felt piano\"."],
                "instrument": ["type": "string", "enum": .array(Instrument.allCases.map { .string($0.title.lowercased()) }),
                               "description": "Only presets of this instrument."],
                "category": ["type": "string", "description": "Only presets in this library category."],
                "limit": ["type": "integer", "minimum": 1, "maximum": 30, "description": "At most this many (default 12)."],
            ], required: ["query"])),
        ToolDefinition(
            name: "load_preset",
            description: "Loads a preset by name onto a part, switching the part on. A layered preset loaded on main brings its own parts with it.",
            parameters: object([
                "name": ["type": "string", "description": "Preset name, as in the catalogue or search results."],
                "part": partArgument,
            ], required: ["name", "part"])),
        ToolDefinition(
            name: "set_part",
            description: "Changes how a part is played: on or off, level, pan, transpose, key range (the lower part's highest key is the split point), velocity range. Also Morph, the main/coupled balance.",
            parameters: object([
                "part": partArgument,
                "enabled": ["type": "boolean", "description": "Switch the part on or off (main is always on)."],
                "level_db": ["type": "number", "minimum": -60, "maximum": 6, "description": "Part level in dB."],
                "pan": ["type": "number", "minimum": -1, "maximum": 1, "description": "-1 left, 0 centre, 1 right."],
                "transpose": ["type": "integer", "minimum": -48, "maximum": 48, "description": "Semitones."],
                "lowest_key": ["type": ["string", "integer"], "description": "Note name like \"C2\" or MIDI number."],
                "highest_key": ["type": ["string", "integer"], "description": "Note name like \"B3\" or MIDI number. For lower, the split point."],
                "softest": ["type": "integer", "minimum": 1, "maximum": 127, "description": "Lowest velocity the part answers."],
                "hardest": ["type": "integer", "minimum": 1, "maximum": 127, "description": "Highest velocity the part answers."],
                "morph": ["type": "number", "minimum": 0, "maximum": 1, "description": "0 main only, 0.5 both, 1 coupled only."],
            ], required: ["part"])),
        ToolDefinition(
            name: "audition",
            description: "Plays a part's sound offline (a held chord, released) and measures it: peak and held level in dBFS, brightness (spectral centroid, Hz), how much it decays while held, and release time; also the same for the preset it came from, to compare.",
            parameters: object(["part": partArgument], required: ["part"])),
        ToolDefinition(
            name: "play_preview",
            description: "Plays a short phrase on the instrument so the player hears the sound now (all parts that are on sound together).",
            parameters: object([:])),
        ToolDefinition(
            name: "save_patch",
            description: "Saves the whole setup (all parts) as a preset in the player's library. The player is asked to confirm. Only when the player asks to save.",
            parameters: object(["name": ["type": "string", "description": "Preset name."]], required: ["name"])),
        ToolDefinition(
            name: "set_band",
            description: "Sets up the backing band. Give only what should change. A style brings its usual tempo, sounds and chart unless a chart is also given.",
            parameters: object([
                "style": ["type": "string", "description": "Band style name from the catalogue."],
                "chart": ["type": "string", "description": "Name of a built-in chart or one of the player's own."],
                "chord_chart": ["type": "string", "description": "A chart written out, e.g. \"Dm7 G7 | Cmaj7 | % | A7\"."],
                "key": ["type": "string", "description": "Key to play the chart in, e.g. \"F\" or \"Bb\"."],
                "tempo": ["type": "number", "minimum": 40, "maximum": 300, "description": "Beats per minute."],
                "busy": ["type": "number", "minimum": 0, "maximum": 1, "description": "How much the players play."],
                "feel": ["type": "number", "minimum": 0, "maximum": 1, "description": "0 laid back to 1 driving."],
                "swing": ["type": "number", "minimum": 0.5, "maximum": 0.75, "description": "0.5 straight to 0.75 hard swing."],
                "count_in": ["type": "integer", "minimum": 0, "maximum": 4, "description": "Bars of count-in."],
                "choruses": ["type": "integer", "minimum": 0, "maximum": 64, "description": "Times through the chart, 0 for endless."],
                "sounds": object(Dictionary(uniqueKeysWithValues: BandPlayer.allCases.map {
                    ("\($0)", ["type": "string", "description": "Preset name for the \($0.title.lowercased())."] as JSONValue)
                })),
                "levels_db": object(Dictionary(uniqueKeysWithValues: BandPlayer.allCases.map {
                    ("\($0)", ["type": "number", "minimum": -40, "maximum": 6] as JSONValue)
                })),
                "muted": ["type": "array", "items": ["type": "string", "enum": .array(BandPlayer.allCases.map { .string("\($0)") })],
                          "description": "The players to mute; the others play."],
            ])),
        ToolDefinition(
            name: "set_dream",
            description: "Sets up Dream, the slow music that plays itself. Give only what should change.",
            parameters: object([
                "mood": ["type": "string", "description": "Mood name from the catalogue."],
                "key": ["type": "string", "description": "Home key, e.g. \"D\"."],
                "density": ["type": "number", "minimum": 0, "maximum": 1, "description": "How many notes: 0 sparse, 1 full."],
                "minutes": ["type": "integer", "minimum": 0, "maximum": 600, "description": "Sleep timer: fades out after this long; 0 plays on."],
                "new_piece": ["type": "boolean", "description": "Start another piece in the same mood."],
                "tuning": ["type": "string", "enum": .array(DreamModel.Tuning.allCases.map { .string($0.title) })],
                "beat": ["type": "string", "enum": .array(DreamModel.Beat.allCases.map { .string($0.title) }),
                         "description": "Binaural beat (for headphones)."],
            ])),
        ToolDefinition(
            name: "transport",
            description: "Starts or stops the band or Dream. Only when the player asks.",
            parameters: object([
                "target": ["type": "string", "enum": ["band", "dream"]],
                "action": ["type": "string", "enum": ["play", "stop"]],
            ], required: ["target", "action"])),
    ]

    // MARK: Running

    func run(_ call: ToolCall) async -> ToolOutcome {
        guard let controller else { return .failure("The instrument is not ready.") }
        let arguments: [String: JSONValue]
        do {
            arguments = try JSONValue.parse(call.function.arguments).objectValue ?? [:]
        } catch {
            return .failure("The arguments were not valid JSON.")
        }
        let args = Arguments(values: arguments)
        do {
            switch call.function.name {
            case "get_state": return state(controller)
            case "get_parameters": return try parameters(controller, args)
            case "set_parameters": return try setParameters(controller, args)
            case "search_presets": return try searchPresets(controller, args)
            case "load_preset": return try await loadPreset(controller, args)
            case "set_part": return try setPart(controller, args)
            case "audition": return try await audition(controller, args)
            case "play_preview": return playPreview(controller)
            case "save_patch": return try await savePatch(controller, args)
            case "set_band": return try setBand(controller, args)
            case "set_dream": return try setDream(controller, args)
            case "transport": return try transport(controller, args)
            default:
                if let outcome = try await runTakeTool(call.function.name, controller, args) { return outcome }
                return .failure("There is no tool called \(call.function.name).")
            }
        } catch let problem as ToolProblem {
            return .failure(problem.message)
        } catch {
            return .failure(error.localizedDescription)
        }
    }

    // MARK: State

    /// The setup in one line, added to each of the player's messages.
    func stateLine() -> String {
        guard let controller else { return "" }
        var parts: [String] = []
        for part in KeyboardPart.displayOrder {
            let layout = controller.model(of: part).layout
            guard part == .main || layout.enabled else { continue }
            let edited = controller.isModified(part) ? ", edited" : ""
            var line = "\(part) = \(controller.presetName(of: part) ?? "no sound") (\(controller.instrument(of: part).title.lowercased())\(edited)"
            if part != .main || layout != PartLayout.wholeKeyboard {
                line += ", keys \(NoteName.of(layout.keyLow))–\(NoteName.of(layout.keyHigh))"
            }
            if layout.levelDb != 0 { line += ", \(AssistantPrompt.number(layout.levelDb)) dB" }
            if layout.transpose != 0 { line += ", transpose \(layout.transpose)" }
            parts.append(line + ")")
        }
        let off = KeyboardPart.displayOrder.filter { $0 != .main && !controller.model(of: $0).layout.enabled }
        if !off.isEmpty { parts.append("off: " + off.map { "\($0)" }.joined(separator: ", ")) }
        let band = controller.band
        let bandLine = "band: \(band.style.name), \(band.chart?.name ?? "own chart"), key \(band.keyLabel(band.key)), \(AssistantPrompt.number(band.tempo)) BPM, \(band.isPlaying ? "playing" : "stopped")"
        let dream = controller.dream
        let dreamLine = "dream: \(dream.mood?.name ?? "-"), \(dream.isPlaying ? "playing" : "stopped")"
        return "Setup now: " + parts.joined(separator: "; ") + ". " + bandLine + ". " + dreamLine + "."
    }

    private func state(_ controller: EngineController) -> ToolOutcome {
        var parts: [JSONValue] = []
        for part in KeyboardPart.displayOrder {
            let layout = controller.model(of: part).layout
            parts.append([
                "part": .string("\(part)"),
                "on": .bool(part == .main || layout.enabled),
                "sound": controller.presetName(of: part).map(JSONValue.string) ?? .null,
                "instrument": .string(controller.instrument(of: part).title.lowercased()),
                "edited": .bool(controller.isModified(part)),
                "level_db": .double(Double(layout.levelDb)),
                "pan": .double(Double(layout.pan)),
                "transpose": .int(layout.transpose),
                "keys": .string("\(NoteName.of(layout.keyLow))–\(NoteName.of(layout.keyHigh))"),
                "velocities": .string("\(layout.velocityLow)–\(layout.velocityHigh)"),
            ])
        }
        let band = controller.band
        let dream = controller.dream
        let result: JSONValue = [
            "selected_part": .string("\(controller.selectedPart)"),
            "parts": .array(parts),
            "morph": .double(Double(controller.morph)),
            "recording": .bool(controller.take.isRecording),
            "band": [
                "playing": .bool(band.isPlaying),
                "style": .string(band.style.name),
                "chart": band.chart.map { .string($0.name) } ?? .string("written out: " + band.customChart),
                "key": .string(band.keyLabel(band.key)),
                "tempo": .double(Double(band.tempo)),
                "busy": .double(Double(band.busy)),
                "feel": .double(Double(band.feel)),
                "swing": .double(Double(band.swing)),
                "sounds": .object(Dictionary(uniqueKeysWithValues: BandPlayer.allCases.map { ("\($0)", .string(band.sound(of: $0))) })),
                "levels_db": .object(Dictionary(uniqueKeysWithValues: BandPlayer.allCases.map { ("\($0)", .double(Double(band.level(of: $0)))) })),
                "muted": .array(BandPlayer.allCases.filter { band.isMuted($0) }.map { .string("\($0)") }),
                "my_charts": .array(band.userCharts.map { .string($0.name) }),
            ],
            "dream": [
                "playing": .bool(dream.isPlaying),
                "mood": .string(dream.mood?.name ?? ""),
                "key": .string(BandModel.noteNames[dream.key]),
                "density": .double(Double(dream.saved.density)),
                "minutes": .int(dream.saved.minutes),
                "tuning": .string(dream.saved.tuning.title),
                "beat": .string(dream.saved.beat.title),
            ],
        ]
        return ToolOutcome(result: result.jsonText, summary: "Looked at the setup")
    }

    // MARK: Knobs

    /// The knobs a part's sound has: those of its instrument, not hidden.
    private func knobs(of part: KeyboardPart, _ controller: EngineController) -> [ParameterState] {
        let instrument = controller.instrument(of: part)
        return controller.parameters.filter { $0.descriptor.isVisible(for: instrument) && $0.descriptor.id != "volume" }
    }

    private static func display(_ value: Float, _ descriptor: ParameterDescriptor) -> JSONValue {
        switch descriptor.kind {
        case .choice: return .string(descriptor.choiceLabel(for: value) ?? AssistantPrompt.number(value))
        case .toggle: return .bool(value >= 0.5)
        default:
            if descriptor.isInteger { return .int(Int(value.rounded())) }
            return .double(Double(String(format: "%.4g", value)) ?? Double(value))
        }
    }

    private static func text(_ value: Float, _ descriptor: ParameterDescriptor) -> String {
        switch descriptor.kind {
        case .choice: return descriptor.choiceLabel(for: value) ?? AssistantPrompt.number(value)
        case .toggle: return value >= 0.5 ? "on" : "off"
        default: return ParameterFormatter.string(for: value, of: descriptor)
        }
    }

    private func parameters(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        let part = try args.part()
        let available = knobs(of: part, controller)
        var chosen = available
        var unknown: [String] = []
        if let ids = args.strings("ids"), !ids.isEmpty {
            chosen = []
            for id in ids {
                if let match = available.first(where: { $0.descriptor.id == id }) { chosen.append(match) } else { unknown.append(id) }
            }
        }
        let values = controller.values(of: part)
        let preset = controller.presetValues(of: part)
        var current: [String: JSONValue] = [:]
        var changed: [String: JSONValue] = [:]
        for parameter in chosen {
            let descriptor = parameter.descriptor
            let value = values[descriptor.id] ?? descriptor.defaultValue
            current[descriptor.id] = Self.display(value, descriptor)
            if let was = preset?[descriptor.id], abs(was - value) > (descriptor.maxValue - descriptor.minValue) * 1e-4 {
                changed[descriptor.id] = ["preset": Self.display(was, descriptor), "now": Self.display(value, descriptor)]
            }
        }
        var result: [String: JSONValue] = [
            "part": .string("\(part)"),
            "instrument": .string(controller.instrument(of: part).title.lowercased()),
            "sound": controller.presetName(of: part).map(JSONValue.string) ?? .null,
            "values": .object(current),
            "changed_from_preset": .object(changed),
        ]
        if !unknown.isEmpty {
            result["unknown_ids"] = .array(unknown.map(JSONValue.string))
            result["note"] = "Unknown ids are not knobs of this part's instrument."
        }
        return ToolOutcome(result: JSONValue.object(result).jsonText, summary: "Read the \(part) part's knobs")
    }

    private func setParameters(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        let part = try args.part()
        if part != .main, !controller.model(of: part).layout.enabled, controller.presetName(of: part) == nil {
            throw ToolProblem("The \(part) part is off and has no sound; load a preset onto it first.")
        }
        guard let changes = args.values["changes"]?.arrayValue, !changes.isEmpty else {
            throw ToolProblem("changes must list at least one knob.")
        }
        let available = knobs(of: part, controller)
        var planned: [(ParameterState, Float, Float?)] = []  // parameter, value, requested if clamped
        var errors: [JSONValue] = []
        for change in changes {
            guard let id = change["id"]?.stringValue else {
                errors.append("A change has no id.")
                continue
            }
            guard let parameter = available.first(where: { $0.descriptor.id == id })
                ?? available.first(where: { $0.descriptor.name.caseInsensitiveCompare(id) == .orderedSame }) else {
                let instrument = controller.instrument(of: part).title.lowercased()
                let near = Self.nearest(id, in: available.map(\.descriptor.id))
                errors.append(.string("\(id) is not a knob of the \(part) part's instrument (\(instrument))"
                                      + (near.isEmpty ? "." : "; did you mean \(near.joined(separator: ", "))?")))
                continue
            }
            do {
                let requested = try Self.value(change["value"], for: parameter.descriptor)
                let clamped = parameter.descriptor.clamped(requested)
                planned.append((parameter, clamped, abs(clamped - requested) > 1e-6 ? requested : nil))
            } catch let problem as ToolProblem {
                errors.append(.string("\(id): \(problem.message)"))
            }
        }
        // The same knob twice keeps its first "before".
        let current = controller.values(of: part)
        let before = Dictionary(planned.map { ($0.0.descriptor.id, current[$0.0.descriptor.id] ?? 0) },
                                uniquingKeysWith: { first, _ in first })
        let applied = controller.setValues(planned.map { ($0.0, $0.1) }, on: part)
        var lines: [String] = []
        var results: [JSONValue] = []
        for ((parameter, value), plan) in zip(applied, planned) {
            let descriptor = parameter.descriptor
            let was = before[descriptor.id] ?? value
            var entry: [String: JSONValue] = ["id": .string(descriptor.id), "value": Self.display(value, descriptor),
                                              "was": Self.display(was, descriptor)]
            if let requested = plan.2 {
                entry["clamped_from"] = .double(Double(requested))
            }
            if descriptor.requiresRebuild { entry["rebuilds"] = true }
            results.append(.object(entry))
            if abs(was - value) > 1e-7 {
                lines.append("\(descriptor.name) \(Self.text(was, descriptor)) → \(Self.text(value, descriptor))")
            }
        }
        var result: [String: JSONValue] = ["part": .string("\(part)"), "applied": .array(results)]
        if !errors.isEmpty { result["errors"] = .array(errors) }
        let summary = lines.isEmpty ? "\(part.title): no change" : "\(part.title): " + lines.joined(separator: ", ")
        return ToolOutcome(result: JSONValue.object(result).jsonText, summary: summary,
                           isError: applied.isEmpty && !errors.isEmpty, changedSetup: !lines.isEmpty)
    }

    /// Reads a value the model gave for a knob: a number, a choice label, or a switch state.
    static func value(_ given: JSONValue?, for descriptor: ParameterDescriptor) throws -> Float {
        guard let given else { throw ToolProblem("no value given.") }
        switch descriptor.kind {
        case .choice:
            if let label = given.stringValue {
                if let index = descriptor.choices.firstIndex(where: { $0.caseInsensitiveCompare(label) == .orderedSame }) {
                    return descriptor.minValue + Float(index)
                }
                if let number = Float(label) { return number }
                throw ToolProblem("\"\(label)\" is not one of " + descriptor.choices.map { "\"\($0)\"" }.joined(separator: ", ") + ".")
            }
            if let number = given.doubleValue { return Float(number) }
        case .toggle:
            if let on = given.boolValue { return on ? descriptor.maxValue : descriptor.minValue }
            if let word = given.stringValue?.lowercased() {
                if ["on", "true", "yes"].contains(word) { return descriptor.maxValue }
                if ["off", "false", "no"].contains(word) { return descriptor.minValue }
            }
            if let number = given.doubleValue { return Float(number) }
        default:
            if let number = given.doubleValue { return Float(number) }
            if let text = given.stringValue, let number = Float(text.trimmingCharacters(in: .whitespaces)) { return number }
        }
        throw ToolProblem("\(given.jsonText) is not a value this knob takes.")
    }

    /// Up to three names that look like `name`, for an error message.
    static func nearest(_ name: String, in names: [String]) -> [String] {
        let words = Set(name.lowercased().split(whereSeparator: { $0 == "_" || $0 == " " }).map(String.init))
        return names
            .map { candidate -> (String, Int) in
                let theirs = Set(candidate.lowercased().split(separator: "_").map(String.init))
                return (candidate, words.intersection(theirs).count)
            }
            .filter { $0.1 > 0 }
            .sorted { $0.1 > $1.1 }
            .prefix(3).map(\.0)
    }

    // MARK: Presets

    private func searchPresets(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        let query = try args.string("query")
        let words = LibrarySearch.words(in: query)
        let instrument = try args.instrument("instrument")
        let category = args.optionalString("category").map(LibrarySearch.fold)
        let limit = min(max(args.int("limit") ?? 12, 1), 30)
        let folded = LibrarySearch.fold(query)
        struct Ranked {
            let item: LibraryItem
            let score: Int
            let position: Int
        }
        var ranked: [Ranked] = []
        for (position, item) in controller.library.items.enumerated() {
            if let instrument, item.instrument != instrument { continue }
            if let category, !LibrarySearch.fold(item.category).contains(category) { continue }
            var score = words.filter { item.searchKey.contains($0) }.count * 2
            if LibrarySearch.fold(item.name).contains(folded) { score += 3 }
            if words.isEmpty || score > 0 { ranked.append(Ranked(item: item, score: score, position: position)) }
        }
        ranked.sort { $0.score != $1.score ? $0.score > $1.score : $0.position < $1.position }
        let results: [JSONValue] = ranked.prefix(limit).map { entry in
            let item = entry.item
            let row: JSONValue = [
                "name": .string(item.name), "category": .string(item.category),
                "instrument": .string(item.instrument.title.lowercased()),
                "tags": .array(item.tags.map(JSONValue.string)), "description": .string(item.description),
                "yours": .bool(item.isUser),
            ]
            return row
        }
        let summary = "Searched presets for “\(query)”: \(results.count) found"
        return ToolOutcome(result: (["presets": .array(results)] as JSONValue).jsonText, summary: summary)
    }

    /// A library item by name: exact first, then the one name that contains it.
    func item(named name: String, _ controller: EngineController) throws -> LibraryItem {
        let items = controller.library.items
        if let exact = items.first(where: { $0.name.caseInsensitiveCompare(name) == .orderedSame }) { return exact }
        let folded = LibrarySearch.fold(name)
        let partial = items.filter { LibrarySearch.fold($0.name).contains(folded) }
        if partial.count == 1, let only = partial.first { return only }
        if partial.count > 1 {
            throw ToolProblem("Several presets match \"\(name)\": " + partial.prefix(8).map(\.name).joined(separator: ", ") + ".")
        }
        throw ToolProblem("There is no preset called \"\(name)\". Use search_presets to find one.")
    }

    private func loadPreset(_ controller: EngineController, _ args: Arguments) async throws -> ToolOutcome {
        let part = try args.part()
        let item = try item(named: try args.string("name"), controller)
        let layered = item.factoryIndex.flatMap { index in controller.factoryPresets.first { $0.index == index }?.isLayered } ?? false
        await controller.load(item, onto: part)
        var result: [String: JSONValue] = ["loaded": .string(item.name), "part": .string("\(part)"),
                                           "instrument": .string(item.instrument.title.lowercased()),
                                           "category": .string(item.category)]
        if layered && part == .main { result["note"] = "A layered preset: it set up its own parts too." }
        return ToolOutcome(result: JSONValue.object(result).jsonText, summary: "\(part.title): loaded \(item.name)",
                           changedSetup: true)
    }

    private func savePatch(_ controller: EngineController, _ args: Arguments) async throws -> ToolOutcome {
        let name = try args.string("name").trimmingCharacters(in: .whitespacesAndNewlines)
        guard !name.isEmpty else { throw ToolProblem("The name is empty.") }
        let replaces = controller.userPresets.contains { $0.name == name }
        let detail = replaces ? "This replaces your preset of the same name." : "It goes to your presets, with all its parts."
        guard await confirm("Save this patch as “\(name)”?", detail) else {
            return ToolOutcome(result: (["saved": false, "note": "The player chose not to save."] as JSONValue).jsonText,
                               summary: "Not saved")
        }
        controller.saveUserPreset(named: name)
        return ToolOutcome(result: (["saved": true, "name": .string(name)] as JSONValue).jsonText,
                           summary: "Saved “\(name)”")
    }

    // MARK: Parts

    /// A key as a note name ("C4", "F#2", "Bb3") or a MIDI number.
    static func key(_ given: JSONValue) throws -> Int {
        if let number = given.intValue { return number }
        if let text = given.stringValue?.trimmingCharacters(in: .whitespaces), let number = Int(text) { return number }
        guard let text = given.stringValue?.trimmingCharacters(in: .whitespaces), let letter = text.first?.uppercased(),
              let natural = ["C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11][letter] else {
            throw ToolProblem("\(given.jsonText) is not a key; use a name like \"C4\" or a MIDI number.")
        }
        var rest = text.dropFirst()
        var accidental = 0
        while let mark = rest.first, "#♯b♭".contains(mark) {
            accidental += (mark == "#" || mark == "♯") ? 1 : -1
            rest = rest.dropFirst()
        }
        if let midi = Int(rest) { return natural + accidental + (midi + 1) * 12 }
        throw ToolProblem("\(text) is not a key; use a name like \"C4\" or a MIDI number.")
    }

    private func setPart(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        let part = try args.part()
        var notes: [String] = []
        if let enabled = args.bool("enabled"), part != .main {
            controller.updateLayout(part) { $0.enabled = enabled }
            if enabled, controller.presetName(of: part) == nil {
                notes.append("The \(part) part has no sound yet: load a preset onto it.")
            }
        } else if args.bool("enabled") == false {
            notes.append("Main is always on.")
        }
        let first = HammerklavierKeys.first, last = HammerklavierKeys.last
        let low = try args.values["lowest_key"].map(Self.key)
        let high = try args.values["highest_key"].map(Self.key)
        controller.updateLayout(part) { layout in
            if let level = args.double("level_db") { layout.levelDb = Float(min(max(level, -60), 6)) }
            if let pan = args.double("pan") { layout.pan = Float(min(max(pan, -1), 1)) }
            if let transpose = args.int("transpose") { layout.transpose = min(max(transpose, -48), 48) }
            if let low { layout.keyLow = min(max(low, first), last) }
            if let high { layout.keyHigh = min(max(high, first), last) }
            if layout.keyLow > layout.keyHigh { swap(&layout.keyLow, &layout.keyHigh) }
            if let soft = args.int("softest") { layout.velocityLow = min(max(soft, 1), 127) }
            if let hard = args.int("hardest") { layout.velocityHigh = min(max(hard, 1), 127) }
            if layout.velocityLow > layout.velocityHigh { swap(&layout.velocityLow, &layout.velocityHigh) }
        }
        if let morph = args.double("morph") { controller.setMorph(Float(morph)) }
        let layout = controller.model(of: part).layout
        var result: [String: JSONValue] = [
            "part": .string("\(part)"), "on": .bool(part == .main || layout.enabled),
            "level_db": .double(Double(layout.levelDb)), "pan": .double(Double(layout.pan)),
            "transpose": .int(layout.transpose),
            "keys": .string("\(NoteName.of(layout.keyLow))–\(NoteName.of(layout.keyHigh))"),
            "velocities": .string("\(layout.velocityLow)–\(layout.velocityHigh)"),
            "morph": .double(Double(controller.morph)),
        ]
        if !notes.isEmpty { result["notes"] = .array(notes.map(JSONValue.string)) }
        let summary = "\(part.title): \(layout.enabled || part == .main ? "on" : "off"), keys \(NoteName.of(layout.keyLow))–\(NoteName.of(layout.keyHigh)), \(AssistantPrompt.number(layout.levelDb)) dB"
        return ToolOutcome(result: JSONValue.object(result).jsonText, summary: summary, changedSetup: true)
    }

    // MARK: Hearing

    private func audition(_ controller: EngineController, _ args: Arguments) async throws -> ToolOutcome {
        let part = try args.part()
        if part != .main, controller.presetName(of: part) == nil {
            throw ToolProblem("The \(part) part has no sound to audition.")
        }
        let now = controller.values(of: part)
        let mainNow = controller.values(of: .main)
        func indexed(_ values: [String: Float]) -> [(Int, Float)] {
            controller.parameters.compactMap { parameter in
                let id = parameter.descriptor.id
                let value = parameter.descriptor.isShared ? mainNow[id] : values[id]
                return value.map { (parameter.descriptor.index, $0) }
            }
        }
        let current = indexed(now)
        let preset = controller.presetValues(of: part).map(indexed)
        let drums = controller.instrument(of: part) == .drums
        let measured = await Task.detached(priority: .userInitiated) { () -> (AssistantAudition.Measurement?, AssistantAudition.Measurement?) in
            (AssistantAudition.measure(values: current, drums: drums),
             preset.flatMap { AssistantAudition.measure(values: $0, drums: drums) })
        }.value
        guard let sound = measured.0 else { throw ToolProblem("The sound could not be rendered.") }
        func json(_ m: AssistantAudition.Measurement) -> JSONValue {
            ["peak_dbfs": .double(Double(Self.round(m.peakDb))), "held_dbfs": .double(Double(Self.round(m.heldDb))),
             "brightness_hz": .int(Int(m.brightnessHz.rounded())),
             "decay_while_held_db": .double(Double(Self.round(m.sustainDropDb))),
             "release_seconds": .double(Double(Self.round(m.releaseSeconds)))]
        }
        var result: [String: JSONValue] = ["part": .string("\(part)"), "now": json(sound)]
        var warnings: [JSONValue] = []
        if sound.isSilent { warnings.append("It is silent.") }
        if sound.clips { warnings.append("It reaches full scale and may clip.") }
        var summary = "Auditioned \(part): \(AssistantPrompt.number(Self.round(sound.heldDb))) dBFS, \(Int(sound.brightnessHz.rounded())) Hz"
        if let original = measured.1 {
            result["preset"] = json(original)
            let louder = Self.round(sound.heldDb - original.heldDb)
            result["compared_with_preset"] = [
                "level_db": .double(Double(louder)),
                "brightness_ratio": .double(Double(Self.round(original.brightnessHz > 0 ? sound.brightnessHz / original.brightnessHz : 1))),
            ]
            if abs(louder) > 3 { warnings.append(.string("It is \(abs(louder)) dB \(louder > 0 ? "louder" : "quieter") than its preset.")) }
            summary += String(format: " (%+.1f dB vs preset)", louder)
        }
        if !warnings.isEmpty { result["warnings"] = .array(warnings) }
        return ToolOutcome(result: JSONValue.object(result).jsonText, summary: summary)
    }

    private static func round(_ value: Float) -> Float { (value * 10).rounded() / 10 }

    private func playPreview(_ controller: EngineController) -> ToolOutcome {
        guard controller.preview.isEnabled else {
            return ToolOutcome(result: (["played": false, "note": "Sound previews are switched off in the library."] as JSONValue).jsonText,
                               summary: "Previews are off")
        }
        guard controller.canPreview else {
            return ToolOutcome(result: (["played": false, "note": "Not now: the instrument is recording or playing."] as JSONValue).jsonText,
                               summary: "Could not play a preview now")
        }
        controller.preview.play(PreviewPhrase.notes(for: controller.library.item(for: controller.loadedPreset)))
        return ToolOutcome(result: (["played": true] as JSONValue).jsonText, summary: "Played a preview")
    }

    // MARK: Band and Dream

    /// A pitch class from a key name ("F#", "Bb").
    static func pitchClass(_ name: String) throws -> Int {
        let midi = try key(.string(name.trimmingCharacters(in: .whitespaces) + "4"))
        return ((midi % 12) + 12) % 12
    }

    private func setBand(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        let band = controller.band
        var done: [String] = []
        let chartName = args.optionalString("chart")
        let written = args.optionalString("chord_chart")
        if let name = args.optionalString("style") {
            guard let style = band.styles.first(where: { $0.name.caseInsensitiveCompare(name) == .orderedSame })
                ?? band.styles.first(where: { LibrarySearch.fold($0.name).contains(LibrarySearch.fold(name)) }) else {
                throw ToolProblem("There is no band style called \"\(name)\".")
            }
            band.choose(style: style.index, withChart: chartName == nil && written == nil)
            done.append("style \(style.name)")
        }
        if let name = chartName {
            guard let chart = band.charts.first(where: { $0.name.caseInsensitiveCompare(name) == .orderedSame })
                ?? band.charts.first(where: { LibrarySearch.fold($0.name).contains(LibrarySearch.fold(name)) }) else {
                throw ToolProblem("There is no chart called \"\(name)\".")
            }
            band.choose(chart: chart)
            done.append("chart \(chart.name)")
        }
        if let written {
            band.setCustomChart(written)
            if let problem = band.chartProblem {
                band.clearChartProblem()
                throw ToolProblem(problem + " Check the chord symbols against the chart syntax.")
            }
            done.append("chart written out")
        }
        if let key = args.optionalString("key") {
            let target = try Self.pitchClass(key)
            let root = BandModel.noteNames.firstIndex(of: band.keyLabel(0)) ?? 0
            band.choose(key: (target - root + 12) % 12)
            done.append("key \(band.keyLabel(band.key))")
        }
        if let tempo = args.double("tempo") { band.setTempo(Float(tempo)); done.append("\(AssistantPrompt.number(band.tempo)) BPM") }
        if let busy = args.double("busy") { band.setBusy(Float(busy)); done.append("busy \(AssistantPrompt.number(band.busy))") }
        if let feel = args.double("feel") { band.setFeel(Float(feel)); done.append("feel \(AssistantPrompt.number(band.feel))") }
        if let swing = args.double("swing") { band.setSwing(Float(swing)); done.append("swing \(AssistantPrompt.number(band.swing))") }
        if let countIn = args.int("count_in") { band.setCountIn(countIn); done.append("count-in \(band.countIn)") }
        if let choruses = args.int("choruses") { band.setChoruses(choruses); done.append("\(band.choruses) choruses") }
        if let sounds = args.values["sounds"]?.objectValue {
            for (name, value) in sounds {
                guard let player = BandPlayer.allCases.first(where: { "\($0)" == name }), let preset = value.stringValue else { continue }
                let item = try item(named: preset, controller)
                band.setSound(item.name, of: player)
                done.append("\(player.title.lowercased()) \(item.name)")
            }
        }
        if let levels = args.values["levels_db"]?.objectValue {
            for (name, value) in levels {
                guard let player = BandPlayer.allCases.first(where: { "\($0)" == name }), let level = value.doubleValue else { continue }
                band.setLevel(Float(min(max(level, -40), 6)), of: player)
                done.append("\(player.title.lowercased()) \(AssistantPrompt.number(Float(level))) dB")
            }
        }
        if let muted = args.strings("muted") {
            for player in BandPlayer.allCases where band.isMuted(player) != muted.contains("\(player)") {
                band.toggleMute(player)
            }
            done.append(muted.isEmpty ? "nobody muted" : "muted " + muted.joined(separator: ", "))
        }
        guard !done.isEmpty else { throw ToolProblem("Nothing to change was given.") }
        let result: JSONValue = ["band": .string(done.joined(separator: ", ")),
                                 "chart_now": .array(band.bars.prefix(64).map(JSONValue.string)),
                                 "key": .string(band.keyLabel(band.key)), "playing": .bool(band.isPlaying)]
        return ToolOutcome(result: result.jsonText, summary: "Band: " + done.joined(separator: ", "), changedSetup: true)
    }

    private func setDream(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        let dream = controller.dream
        var done: [String] = []
        if let name = args.optionalString("mood") {
            guard let mood = dream.moods.first(where: { $0.name.caseInsensitiveCompare(name) == .orderedSame }) else {
                throw ToolProblem("There is no mood called \"\(name)\"; the moods are " + dream.moods.map(\.name).joined(separator: ", ") + ".")
            }
            dream.choose(mood: mood.index)
            done.append("mood \(mood.name)")
        }
        if let key = args.optionalString("key") {
            dream.choose(key: try Self.pitchClass(key))
            done.append("key \(BandModel.noteNames[dream.key])")
        }
        if let density = args.double("density") { dream.setDensity(Float(density)); done.append("density \(AssistantPrompt.number(dream.saved.density))") }
        if let minutes = args.int("minutes") { dream.setMinutes(minutes); done.append(minutes == 0 ? "no timer" : "\(minutes) min timer") }
        if let name = args.optionalString("tuning") {
            guard let tuning = DreamModel.Tuning.allCases.first(where: { $0.title.caseInsensitiveCompare(name) == .orderedSame }) else {
                throw ToolProblem("Tunings are " + DreamModel.Tuning.allCases.map(\.title).joined(separator: ", ") + ".")
            }
            dream.setTuning(tuning)
            done.append("tuning \(tuning.title)")
        }
        if let name = args.optionalString("beat") {
            guard let beat = DreamModel.Beat.allCases.first(where: { $0.title.caseInsensitiveCompare(name) == .orderedSame
                || "\($0)".caseInsensitiveCompare(name) == .orderedSame }) else {
                throw ToolProblem("Beats are " + DreamModel.Beat.allCases.map(\.title).joined(separator: ", ") + ".")
            }
            dream.setBeat(beat)
            done.append("beat \(beat.title)")
        }
        if args.bool("new_piece") == true { dream.newPiece(); done.append("a new piece") }
        guard !done.isEmpty else { throw ToolProblem("Nothing to change was given.") }
        let result: JSONValue = ["dream": .string(done.joined(separator: ", ")), "piece": .string(dream.pieceDescription),
                                 "playing": .bool(dream.isPlaying)]
        return ToolOutcome(result: result.jsonText, summary: "Dream: " + done.joined(separator: ", "), changedSetup: true)
    }

    private func transport(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        let target = try args.string("target")
        let play = try args.string("action") == "play"
        switch target {
        case "band":
            let band = controller.band
            if play, !band.isPlaying { band.togglePlay() } else if !play, band.isPlaying { band.stop() }
        case "dream":
            let dream = controller.dream
            if play, !dream.isPlaying { dream.togglePlay() } else if !play, dream.isPlaying { dream.stop() }
        default:
            throw ToolProblem("target is band or dream.")
        }
        let summary = "\(target == "band" ? "Band" : "Dream"): \(play ? "play" : "stop")"
        return ToolOutcome(result: (["done": .string(summary)] as JSONValue).jsonText, summary: summary)
    }
}

/// A tool call that cannot be carried out, with a message for the model.
struct ToolProblem: Error {
    let message: String
    init(_ message: String) { self.message = message }
}

/// A tool call's arguments, read with checks.
struct Arguments {
    let values: [String: JSONValue]

    func string(_ key: String) throws -> String {
        guard let text = values[key]?.stringValue, !text.isEmpty else { throw ToolProblem("\(key) is required.") }
        return text
    }

    func optionalString(_ key: String) -> String? {
        values[key]?.stringValue.flatMap { $0.isEmpty ? nil : $0 }
    }

    func strings(_ key: String) -> [String]? { values[key]?.arrayValue?.compactMap(\.stringValue) }
    func double(_ key: String) -> Double? { values[key]?.doubleValue ?? values[key]?.stringValue.flatMap(Double.init) }
    func int(_ key: String) -> Int? { double(key).map { Int($0.rounded()) } }
    func bool(_ key: String) -> Bool? { values[key]?.boolValue }

    func part(_ key: String = "part") throws -> KeyboardPart {
        let name = try string(key).lowercased()
        guard let part = KeyboardPart.allCases.first(where: { "\($0)" == name }) else {
            throw ToolProblem("\(name) is not a part; parts are main, coupled, lower and pedal.")
        }
        return part
    }

    func instrument(_ key: String) throws -> Instrument? {
        guard let name = optionalString(key)?.lowercased() else { return nil }
        guard let instrument = Instrument.allCases.first(where: { $0.title.lowercased() == name }) else {
            throw ToolProblem("\(name) is not an instrument.")
        }
        return instrument
    }
}

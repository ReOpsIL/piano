import Arranger
import AssistantKit
import Foundation

/// The tools that make takes: write one in note text, read it back, change it with exact
/// operations (key, rhythm, hands, simplify, comping), play it, and save it.
///
/// The model writes notes only when it must (transcribing a picture, composing a line). Anything
/// that can be done by rule is an operation here, so it is exact and costs no output.
extension AssistantTools {
    fileprivate static func schema(_ properties: [String: JSONValue], required: [String] = []) -> JSONValue {
        ["type": "object", "properties": .object(properties),
         "required": .array(required.map(JSONValue.string)), "additionalProperties": false]
    }

    fileprivate static let targets: JSONValue = [
        "type": "string", "enum": .array(PartTarget.allCases.map { .string($0.rawValue) }),
        "description": "Who plays the track: a keyboard part (main, coupled, lower, pedal: each its own sound, whatever its key range) or keys (as if played on the keyboard, through the splits and layers). Give tracks that need different sounds different parts.",
    ]

    fileprivate static let trackNames: JSONValue = [
        "type": "array", "items": ["type": "string"], "description": "Track names; leave out for all tracks.",
    ]

    static let takeDefinitions: [ToolDefinition] = [
        ToolDefinition(
            name: "write_take",
            description: "Writes the current take (replacing it, or with add_tracks only adding or replacing the tracks given) from note text, gives each track's part its sound and switches it on. Note text: notes as C4 (middle C), F#3, Bb2; chords [C4 E4 G4]; rest r; :length in quarter-note beats (1, 0.5, 1.5, 1/3 for triplets; kept until changed); @velocity 1-127 or pp-ff; ~ ties to the same note next; | bar lines (checked against the meter); drum tracks may use kick, snare, hat, openhat, ride, crash, tom1, tom2, tom3, rim, clap. Each voice is one line from the start; a held note under a moving line needs a second voice. Bars that do not add up come back as warnings: fix them.",
            parameters: schema([
                "title": ["type": "string"],
                "tempo": ["type": "number", "minimum": 20, "maximum": 400, "description": "Quarter-note beats per minute."],
                "meter": ["type": "string", "description": "Time signature, e.g. \"4/4\", \"3/4\", \"6/8\"."],
                "key": ["type": "string", "description": "e.g. \"F major\", \"D minor\", \"E dorian\"."],
                "chords": ["type": "string", "description": "Chord chart, one bar a cell: \"C | Am7 | Dm7 G7 | C\" (\"%\" repeats a bar, \"C:3 G7:1\" gives beats)."],
                "add_tracks": ["type": "boolean", "description": "Keep the take and add these tracks (a track with the same name is replaced)."],
                "tracks": ["type": "array", "minItems": 1, "items": schema([
                    "name": ["type": "string", "description": "e.g. \"Melody\", \"Piano right hand\", \"Bass\", \"Drums\"."],
                    "part": targets,
                    "sound": ["type": "string", "description": "Preset name for the part (search_presets). Leave out to keep the part's sound."],
                    "drums": ["type": "boolean", "description": "A drum track (General MIDI drum notes)."],
                    "voices": ["type": "array", "minItems": 1, "items": ["type": "string"], "description": "Note text, one string per voice."],
                    "start_bar": ["type": "integer", "minimum": 1, "description": "Bar the voices start at (default 1)."],
                    "sustain_bars": ["type": "array", "items": ["type": "integer"], "description": "Bars to hold the sustain pedal through (pedal changes at each bar)."],
                ], required: ["name", "voices"])],
            ], required: ["tracks"])),
        ToolDefinition(
            name: "read_take",
            description: "The current take: title, tempo, meter, key, chord chart, and each track's part, sound and notes as note text. Large takes are cut: ask for a range of bars.",
            parameters: schema([
                "tracks": trackNames,
                "from_bar": ["type": "integer", "minimum": 1],
                "to_bar": ["type": "integer", "minimum": 1],
                "notes": ["type": "boolean", "description": "False for the outline only, without notes."],
            ])),
        ToolDefinition(
            name: "edit_take",
            description: """
            Changes the current take with exact operations, in order. Ops and their fields:
            transpose {semitones, tracks?} · octave {octaves, tracks} · change_key {key} (to another mode, e.g. major to minor, maps each scale degree) · \
            tempo {bpm} · meter {meter} · stretch {factor: 2 half time, 0.5 double time} · swing {ratio 0.5-0.8 (0.67 jazz), from?, unit? 0.5|0.25, tracks?} · \
            straighten {from? (default 0.67)} · quantize {grid in beats, strength?, tracks?} · keep_bars {from_bar, to_bar} · repeat {times} · \
            velocity {scale? or set?, tracks?} · remove_tracks {tracks} · keep_tracks {tracks} · split_hands {track, at? (MIDI or name, default C4)} · \
            keep_hand {hand: right|left} · melody_only {tracks?} · simplify {level 1-3, tracks?} · set_chords {chart} · detect_chords {every? beats} · \
            comp {style: block|shell|rootless|ballad|stride|bossa|arpeggio|walking, name?, part?, sound?} (writes an accompaniment track from the chord symbols) · \
            set_track {track, name?, part?, sound?, drums?} · title {title}.
            """,
            parameters: schema([
                "changes": ["type": "array", "minItems": 1, "items": schema([
                    "op": ["type": "string", "enum": ["transpose", "octave", "change_key", "tempo", "meter", "stretch", "swing", "straighten",
                                                      "quantize", "keep_bars", "repeat", "velocity", "remove_tracks", "keep_tracks",
                                                      "split_hands", "keep_hand", "melody_only", "simplify", "set_chords", "detect_chords",
                                                      "comp", "set_track", "title"]],
                    "tracks": trackNames,
                    "track": ["type": "string"],
                    "semitones": ["type": "integer", "minimum": -36, "maximum": 36],
                    "octaves": ["type": "integer", "minimum": -4, "maximum": 4],
                    "key": ["type": "string"],
                    "bpm": ["type": "number", "minimum": 20, "maximum": 400],
                    "meter": ["type": "string"],
                    "factor": ["type": "number"],
                    "ratio": ["type": "number"],
                    "from": ["type": "number"],
                    "unit": ["type": "number"],
                    "grid": ["type": "number"],
                    "strength": ["type": "number", "minimum": 0, "maximum": 1],
                    "from_bar": ["type": "integer", "minimum": 1],
                    "to_bar": ["type": "integer", "minimum": 1],
                    "times": ["type": "integer", "minimum": 2, "maximum": 16],
                    "scale": ["type": "number", "minimum": 0.1, "maximum": 3],
                    "set": ["type": "integer", "minimum": 1, "maximum": 127],
                    "at": ["type": ["string", "integer"]],
                    "hand": ["type": "string", "enum": ["right", "left"]],
                    "level": ["type": "integer", "minimum": 1, "maximum": 3],
                    "chart": ["type": "string"],
                    "every": ["type": "number"],
                    "style": ["type": "string"],
                    "name": ["type": "string"],
                    "part": targets,
                    "sound": ["type": "string"],
                    "drums": ["type": "boolean"],
                    "title": ["type": "string"],
                ], required: ["op"])],
            ], required: ["changes"])),
        ToolDefinition(
            name: "play_take",
            description: "Plays the current take from the start on its parts and sounds (showing it as a score), or stops it.",
            parameters: schema(["action": ["type": "string", "enum": ["play", "stop"]]], required: ["action"])),
        ToolDefinition(
            name: "save_take",
            description: "Saves the current take in the player's takes folder: a MIDI file (each track on its own channel, for any program), its sounds, and the take itself to open again. Only when the player asks to save.",
            parameters: schema(["name": ["type": "string", "description": "File name; the title if left out."]])),
    ]

    // MARK: Running

    func runTakeTool(_ name: String, _ controller: EngineController, _ args: Arguments) async throws -> ToolOutcome? {
        switch name {
        case "write_take": return try await writeTake(controller, args)
        case "read_take": return try readTake(controller, args)
        case "edit_take": return try await editTake(controller, args)
        case "play_take": return try playTake(controller, args)
        case "save_take": return try saveTake(controller, args)
        default: return nil
        }
    }

    private func writeTake(_ controller: EngineController, _ args: Arguments) async throws -> ToolOutcome {
        let adding = args.bool("add_tracks") == true
        var take = adding ? (controller.arrangement.current ?? Arrangement()) : Arrangement()
        if let title = args.optionalString("title") { take.title = title } else if !adding { take.title = "New take" }
        if let tempo = args.double("tempo") { take.tempo = min(max(tempo, 20), 400) }
        if let text = args.optionalString("meter") {
            guard let meter = Meter(text: text) else { throw ToolProblem("\"\(text)\" is not a time signature like 4/4 or 6/8.") }
            take.meter = meter
        }
        if let text = args.optionalString("key") {
            guard let key = Key(text: text) else { throw ToolProblem("\"\(text)\" is not a key like \"F major\" or \"D minor\".") }
            take.key = key
        }
        var warnings: [String] = []
        guard let tracks = args.values["tracks"]?.arrayValue, !tracks.isEmpty else { throw ToolProblem("tracks is required.") }
        for value in tracks {
            let track = Arguments(values: value.objectValue ?? [:])
            let name = try track.string("name")
            let drums = track.bool("drums") ?? false
            let target = try Self.target(track.optionalString("part")) ?? .keys
            let start = Double(max(track.int("start_bar") ?? 1, 1) - 1) * take.beatsPerBar
            var notes: [Note] = []
            for (index, voice) in (track.strings("voices") ?? []).enumerated() {
                do {
                    let parsed = try NoteText.parse(voice, start: start, beatsPerBar: take.beatsPerBar, drums: drums, voice: index + 1)
                    notes += parsed.notes
                    warnings += parsed.warnings.map { "\(name): \($0)" }
                } catch let problem as NoteText.Problem {
                    throw ToolProblem("\(name): \(problem.message)")
                }
            }
            let sustain = (track.values["sustain_bars"]?.arrayValue ?? []).compactMap(\.doubleValue).map { bar -> PedalSpan in
                let begin = (bar - 1) * take.beatsPerBar
                return PedalSpan(start: begin + 0.05, end: begin + take.beatsPerBar - 0.02)
            }
            let made = Track(name: name, target: target, sound: track.optionalString("sound"), isDrums: drums, notes: notes, sustain: sustain)
            if let existing = take.trackIndex(named: name), Arrangement.foldName(take.tracks[existing].name) == Arrangement.foldName(name) {
                take.tracks[existing] = made
            } else {
                take.tracks.append(made)
            }
        }
        if let chart = args.optionalString("chords") {
            do { try take.setChords(chart) } catch let problem as Arrangement.Problem { throw ToolProblem(problem.message) }
        }
        guard take.noteCount > 0 else { throw ToolProblem("The take has no notes.") }
        let before = controller.arrangement.current
        controller.arrangement.set(take)
        let sounds: [String]
        do {
            sounds = try await controller.applyArrangementSounds()
        } catch {
            controller.arrangement.set(before)
            throw error
        }
        var result = Self.outline(take)
        if !warnings.isEmpty { result["warnings"] = .array(warnings.prefix(30).map(JSONValue.string)) }
        if !sounds.isEmpty { result["sounds"] = .array(sounds.map(JSONValue.string)) }
        let summary = "Take “\(take.title)”: \(take.tracks.count) track\(take.tracks.count == 1 ? "" : "s"), \(take.barCount) bars"
            + (warnings.isEmpty ? "" : ", \(warnings.count) bar\(warnings.count == 1 ? "" : "s") to check")
        return ToolOutcome(result: JSONValue.object(result).jsonText, summary: summary, changedSetup: true)
    }

    private func readTake(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        guard let take = controller.arrangement.current else { throw ToolProblem(ArrangementModel.ArrangementMissing().errorDescription ?? "") }
        var chosen: [Int]?
        if let names = args.strings("tracks"), !names.isEmpty {
            do { chosen = try take.indices(names) } catch let problem as Arrangement.Problem { throw ToolProblem(problem.message) }
        }
        let withNotes = args.bool("notes") ?? true
        let result = Self.takeJSON(take, tracks: chosen, from: args.int("from_bar") ?? 1, to: args.int("to_bar"), notes: withNotes)
        return ToolOutcome(result: result.jsonText, summary: "Read the take")
    }

    private func editTake(_ controller: EngineController, _ args: Arguments) async throws -> ToolOutcome {
        guard var take = controller.arrangement.current else { throw ToolProblem(ArrangementModel.ArrangementMissing().errorDescription ?? "") }
        guard let changes = args.values["changes"]?.arrayValue, !changes.isEmpty else { throw ToolProblem("changes is required.") }
        var done: [String] = []
        var soundsChanged = false
        for (index, value) in changes.enumerated() {
            let change = Arguments(values: value.objectValue ?? [:])
            let op = try change.string("op")
            do {
                if let line = try apply(op, change, to: &take) { done.append(line) }
                if ["comp", "set_track"].contains(op) { soundsChanged = true }
            } catch let problem as Arrangement.Problem {
                throw ToolProblem("Change \(index + 1) (\(op)): \(problem.message)" + (done.isEmpty ? "" : " Nothing was changed."))
            } catch let problem as ToolProblem {
                throw ToolProblem("Change \(index + 1) (\(op)): \(problem.message)" + (done.isEmpty ? "" : " Nothing was changed."))
            }
        }
        guard take.noteCount > 0 else { throw ToolProblem("That would leave no notes; nothing was changed.") }
        let before = controller.arrangement.current
        controller.arrangement.set(take)
        var result = Self.outline(take)
        result["done"] = .array(done.map(JSONValue.string))
        if soundsChanged {
            do {
                let sounds = try await controller.applyArrangementSounds()
                if !sounds.isEmpty { result["sounds"] = .array(sounds.map(JSONValue.string)) }
            } catch {
                controller.arrangement.set(before)
                throw error
            }
        }
        return ToolOutcome(result: JSONValue.object(result).jsonText, summary: "Take: " + done.joined(separator: ", "),
                           changedSetup: true)
    }

    /// Carries out one operation; returns a few words for the chat.
    private func apply(_ op: String, _ c: Arguments, to take: inout Arrangement) throws -> String? {
        let tracks = c.strings("tracks")
        switch op {
        case "transpose":
            guard let semitones = c.int("semitones") else { throw ToolProblem("semitones is required.") }
            try take.transpose(semitones, tracks: tracks)
            return "transposed \(semitones > 0 ? "+" : "")\(semitones)"
        case "octave":
            guard let octaves = c.int("octaves") else { throw ToolProblem("octaves is required.") }
            try take.octave(octaves, tracks: tracks)
            return "octave \(octaves > 0 ? "+" : "")\(octaves)"
        case "change_key":
            let text = try c.string("key")
            guard let key = Key(text: text) else { throw ToolProblem("\"\(text)\" is not a key like \"F major\" or \"D minor\".") }
            try take.changeKey(to: key)
            return "key \(take.key.text)"
        case "tempo":
            guard let bpm = c.double("bpm") else { throw ToolProblem("bpm is required.") }
            take.setTempo(bpm)
            return "\(Int(take.tempo.rounded())) BPM"
        case "meter":
            let text = try c.string("meter")
            guard let meter = Meter(text: text) else { throw ToolProblem("\"\(text)\" is not a time signature.") }
            take.setMeter(meter)
            return "meter \(meter.text)"
        case "stretch":
            guard let factor = c.double("factor") else { throw ToolProblem("factor is required.") }
            try take.stretch(factor)
            return factor > 1 ? "half time" : "double time"
        case "swing":
            try take.swing(ratio: c.double("ratio") ?? 0.67, from: c.double("from") ?? 0.5, unit: c.double("unit") ?? 0.5, tracks: tracks)
            return "swung"
        case "straighten":
            try take.swing(ratio: 0.5, from: c.double("from") ?? 0.67, unit: c.double("unit") ?? 0.5, tracks: tracks)
            return "straight eighths"
        case "quantize":
            guard let grid = c.double("grid") else { throw ToolProblem("grid is required (in beats, e.g. 0.25).") }
            try take.quantize(grid: grid, strength: c.double("strength") ?? 1, tracks: tracks)
            return "quantized to \(NoteText.beats(grid))"
        case "keep_bars":
            guard let from = c.int("from_bar"), let to = c.int("to_bar") else { throw ToolProblem("from_bar and to_bar are required.") }
            try take.keepBars(from: from, to: to)
            return "bars \(from)–\(to)"
        case "repeat":
            try take.repeatAll(c.int("times") ?? 2)
            return "repeated"
        case "velocity":
            let set = c.int("set")
            try take.velocity(scale: c.double("scale"), set: set, tracks: tracks)
            return "velocities"
        case "remove_tracks":
            try take.removeTracks(tracks ?? [])
            return "removed " + (tracks ?? []).joined(separator: ", ")
        case "keep_tracks":
            try take.keepTracks(tracks ?? [])
            return "kept " + (tracks ?? []).joined(separator: ", ")
        case "split_hands":
            var split = 60
            if let at = c.values["at"] { split = try Self.key(at) }
            try take.splitHands(try c.string("track"), at: split)
            return "split into hands"
        case "keep_hand":
            let hand = try c.string("hand")
            try take.keepHand(right: hand == "right")
            return "\(hand) hand only"
        case "melody_only":
            try take.melodyOnly(tracks: tracks)
            return "melody only"
        case "simplify":
            let level = c.int("level") ?? 1
            try take.simplify(level: level, tracks: tracks)
            return "simplified (\(level))"
        case "set_chords":
            try take.setChords(try c.string("chart"))
            return "chords set"
        case "detect_chords":
            take.detectChords(every: c.double("every"))
            return "found \(take.chords.count) chord changes"
        case "comp":
            let style = try c.string("style")
            try take.comp(style: style, name: c.optionalString("name"), target: try Self.target(c.optionalString("part")) ?? .keys,
                          sound: c.optionalString("sound"))
            return "\(style) accompaniment"
        case "set_track":
            let name = try c.string("track")
            let index = try take.indices([name])[0]
            if let rename = c.optionalString("name") { take.tracks[index].name = rename }
            if let target = try Self.target(c.optionalString("part")) { take.tracks[index].target = target }
            if let sound = c.optionalString("sound") { take.tracks[index].sound = sound }
            if let drums = c.bool("drums") { take.tracks[index].isDrums = drums }
            return "track \(take.tracks[index].name)"
        case "title":
            take.title = try c.string("title")
            return "titled “\(take.title)”"
        default:
            throw ToolProblem("There is no operation called \(op).")
        }
    }

    private func playTake(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        let play = try args.string("action") == "play"
        guard let take = controller.arrangement.current else { throw ToolProblem(ArrangementModel.ArrangementMissing().errorDescription ?? "") }
        if play {
            guard !controller.take.isRecording else { throw ToolProblem("Not while the player is recording.") }
            if !controller.score.isShown { controller.score.toggle() }
            controller.playArrangement()
            let seconds = Int(take.lengthSeconds.rounded())
            return ToolOutcome(result: (["playing": true, "seconds": .int(seconds)] as JSONValue).jsonText,
                               summary: "Playing “\(take.title)” (\(seconds / 60):\(String(format: "%02d", seconds % 60)))")
        }
        controller.stopArrangement()
        return ToolOutcome(result: (["playing": false] as JSONValue).jsonText, summary: "Stopped the take")
    }

    private func saveTake(_ controller: EngineController, _ args: Arguments) throws -> ToolOutcome {
        guard let take = controller.arrangement.current else { throw ToolProblem(ArrangementModel.ArrangementMissing().errorDescription ?? "") }
        var name = args.optionalString("name") ?? take.title
        // Never over another take.
        let base = EngineController.fileName(name)
        var candidate = base
        var number = 2
        while FileManager.default.fileExists(atPath: EngineController.takesDirectory.appendingPathComponent(candidate + ".mid").path) {
            candidate = "\(base) \(number)"
            number += 1
        }
        name = candidate
        let url = try controller.saveArrangement(named: name)
        return ToolOutcome(result: (["saved": .string(url.lastPathComponent),
                                     "note": "In the takes folder, with its sounds; the player can also export the MIDI file from the take card."] as JSONValue).jsonText,
                           summary: "Saved “\(url.deletingPathExtension().lastPathComponent)”")
    }

    // MARK: Reading out

    static func target(_ name: String?) throws -> PartTarget? {
        guard let name = name?.lowercased() else { return nil }
        guard let target = PartTarget(rawValue: name) else {
            throw ToolProblem("\(name) is not a part; give keys, main, coupled, lower or pedal.")
        }
        return target
    }

    /// The take without its notes.
    static func outline(_ take: Arrangement) -> [String: JSONValue] {
        var outline: [String: JSONValue] = [
            "title": .string(take.title),
            "tempo": .double(take.tempo),
            "meter": .string(take.meter.text),
            "key": .string(take.key.text),
            "bars": .int(take.barCount),
            "seconds": .int(Int(take.lengthSeconds.rounded())),
            "tracks": .array(take.tracks.map { track in
                var line: [String: JSONValue] = ["name": .string(track.name), "part": .string(track.target.rawValue),
                                                 "notes": .int(track.notes.count)]
                if let sound = track.sound { line["sound"] = .string(sound) }
                if track.isDrums { line["drums"] = true }
                if let range = track.range, !track.isDrums {
                    line["range"] = .string(Pitch.name(range.lowerBound, flats: take.key.prefersFlats) + "–"
                                            + Pitch.name(range.upperBound, flats: take.key.prefersFlats))
                }
                return .object(line)
            }),
        ]
        if !take.chords.isEmpty {
            outline["chords"] = .string(ChordChart.text(take.chords, beatsPerBar: take.beatsPerBar, bars: take.barCount))
        }
        if let source = take.source { outline["source"] = .string(source) }
        return outline
    }

    /// The take with its notes as note text, cut to about `limit` characters of notes.
    static func takeJSON(_ take: Arrangement, tracks chosen: [Int]? = nil, from: Int = 1, to: Int? = nil,
                         notes withNotes: Bool = true, limit: Int = 14_000) -> JSONValue {
        var result = outline(take)
        guard withNotes else { return .object(result) }
        let first = max(from, 1)
        var last = min(to ?? take.barCount, take.barCount)
        var tracks: [JSONValue] = []
        func texts(until last: Int) -> [(Int, [String])] {
            (chosen ?? Array(take.tracks.indices)).map { index in
                (index, NoteText.text(of: take.tracks[index], beatsPerBar: take.beatsPerBar, key: take.key, bars: take.barCount,
                                      fromBar: first, toBar: last))
            }
        }
        var written = texts(until: last)
        var size = written.reduce(0) { $0 + $1.1.reduce(0) { $0 + $1.count } }
        while size > limit, last > first {
            last = first + max((last - first) / 2, 0)
            written = texts(until: last)
            size = written.reduce(0) { $0 + $1.1.reduce(0) { $0 + $1.count } }
        }
        for (index, voices) in written {
            tracks.append(["name": .string(take.tracks[index].name), "voices": .array(voices.map(JSONValue.string))])
        }
        result["notes_from_bar"] = .int(first)
        result["notes_to_bar"] = .int(last)
        result["notes"] = .array(tracks)
        if last < min(to ?? take.barCount, take.barCount) {
            result["cut"] = .string("Only bars \(first)–\(last) fit; read_take with from_bar \(last + 1) for more.")
        }
        return .object(result)
    }
}

extension Arrangement {
    /// Names compared as the take compares them.
    static func foldName(_ text: String) -> String {
        text.lowercased().filter { !$0.isWhitespace && $0 != "-" && $0 != "_" }
    }
}

import Foundation

/// Reads a MusicXML score (partwise, uncompressed) into an arrangement: one track a part, or a
/// part's staves as separate tracks ("Piano right hand", "Piano left hand"), so one hand can be
/// kept or dropped. Ties are joined, grace and cue notes left out, chord symbols kept. Repeats
/// are played once, as written.
public enum MusicXMLReader {
    public struct Problem: Error, Sendable, CustomStringConvertible {
        public let message: String
        public var description: String { message }
    }

    public static func read(_ data: Data, title fallback: String = "Score") throws -> Arrangement {
        let delegate = Delegate()
        let parser = XMLParser(data: data)
        parser.shouldResolveExternalEntities = false
        parser.delegate = delegate
        guard parser.parse() || !delegate.parts.isEmpty else {
            throw Problem(message: "This is not a MusicXML file the app can read" +
                          (parser.parserError.map { " (\($0.localizedDescription))" } ?? "") + ".")
        }
        if delegate.isTimewise {
            throw Problem(message: "This MusicXML file is timewise; export it as partwise (the usual kind).")
        }
        var arrangement = Arrangement(title: delegate.title ?? fallback, tempo: delegate.tempo ?? 100,
                                      meter: delegate.meter ?? Meter(), key: delegate.key ?? Key())
        for part in delegate.parts {
            let name = delegate.partNames[part.id] ?? part.id
            let staves = Set(part.notes.map(\.staff)).sorted()
            for staff in staves {
                var trackName = name
                if staves.count == 2 {
                    trackName += staff == staves[0] ? " right hand" : " left hand"
                } else if staves.count > 2 {
                    trackName += " staff \(staff)"
                }
                let notes = part.notes.filter { $0.staff == staff }.map(\.note)
                arrangement.tracks.append(Track(name: trackName, isDrums: part.isDrums, notes: notes))
            }
        }
        arrangement.chords = delegate.chords.sorted { $0.beat < $1.beat }
        guard arrangement.noteCount > 0 else { throw Problem(message: "The score has no notes the app can read.") }
        return arrangement
    }

    private struct PartNotes {
        var id: String
        var notes: [(note: Note, staff: Int)] = []
        var isDrums = false
    }

    private final class Delegate: NSObject, XMLParserDelegate {
        var parts: [PartNotes] = []
        var partNames: [String: String] = [:]
        var title: String?
        var tempo: Double?
        var meter: Meter?
        var key: Key?
        var chords: [ChordChange] = []
        var isTimewise = false

        private var path: [String] = []
        private var text = ""
        private var scorePartID: String?

        // Position, in beats.
        private var divisions = 1.0
        private var measureStart = 0.0
        private var cursor = 0.0
        private var measureEnd = 0.0
        private var lastNoteStart = 0.0

        // The note being read.
        private var inNote = false
        private var step: String?
        private var alter = 0.0
        private var octave: Int?
        private var duration = 0.0
        private var isRest = false
        private var isChord = false
        private var isGrace = false
        private var isCue = false
        private var tieStart = false
        private var tieStop = false
        private var staff = 1
        private var isUnpitched = false
        private var velocity = 80

        // Ties waiting for their end: (staff, midi) -> index into the part's notes.
        private var openTies: [String: Int] = [:]

        // Fifths and mode, gathered until </key>.
        private var fifths: Int?
        private var mode: String?
        private var beats: Int?
        private var beatType: Int?

        // A chord symbol being read.
        private var harmonyRoot: String?
        private var harmonyAlter = 0
        private var harmonyKind = ""
        private var harmonyKindText: String?
        private var harmonyBass: String?
        private var harmonyBassAlter = 0
        private var harmonyOffset = 0.0
        private var dynamicsVelocity: Int?

        func parser(_ parser: XMLParser, didStartElement name: String, namespaceURI: String?, qualifiedName: String?,
                    attributes: [String: String] = [:]) {
            path.append(name)
            text = ""
            switch name {
            case "score-timewise": isTimewise = true
            case "score-part": scorePartID = attributes["id"]
            case "part":
                parts.append(PartNotes(id: attributes["id"] ?? "P\(parts.count + 1)"))
                measureStart = 0
                cursor = 0
                measureEnd = 0
                openTies = [:]
            case "measure":
                cursor = measureStart
                measureEnd = measureStart
            case "note":
                inNote = true
                step = nil
                alter = 0
                octave = nil
                duration = 0
                isRest = false
                isChord = false
                isGrace = false
                isCue = false
                tieStart = false
                tieStop = false
                staff = 1
                isUnpitched = false
                if let dynamics = attributes["dynamics"], let value = Double(dynamics) {
                    velocity = Int(min(max(value * 0.9, 1), 127))
                }
            case "rest": if inNote { isRest = true }
            case "chord": if inNote { isChord = true }
            case "grace": if inNote { isGrace = true }
            case "cue": if inNote { isCue = true }
            case "unpitched": if inNote { isUnpitched = true }
            case "tie":
                if inNote {
                    if attributes["type"] == "start" { tieStart = true }
                    if attributes["type"] == "stop" { tieStop = true }
                }
            case "sound":
                if tempo == nil, let value = attributes["tempo"].flatMap(Double.init), value > 0 { tempo = value }
                if let value = attributes["dynamics"].flatMap(Double.init) { velocity = Int(min(max(value * 0.9, 1), 127)) }
            case "harmony":
                harmonyRoot = nil
                harmonyAlter = 0
                harmonyKind = ""
                harmonyKindText = nil
                harmonyBass = nil
                harmonyBassAlter = 0
                harmonyOffset = 0
            case "kind":
                harmonyKindText = attributes["text"]
            case "key":
                fifths = nil
                mode = nil
            case "time":
                beats = nil
                beatType = nil
            case "p", "pp", "ppp", "mp", "mf", "f", "ff", "fff":
                if path.contains("dynamics") {
                    dynamicsVelocity = ["ppp": 25, "pp": 40, "p": 55, "mp": 70, "mf": 85, "f": 100, "ff": 112, "fff": 124][name]
                }
            default: break
            }
        }

        func parser(_ parser: XMLParser, foundCharacters string: String) {
            text += string
        }

        func parser(_ parser: XMLParser, didEndElement name: String, namespaceURI: String?, qualifiedName: String?) {
            defer { path.removeLast() }
            let value = text.trimmingCharacters(in: .whitespacesAndNewlines)
            let parent = path.count >= 2 ? path[path.count - 2] : ""
            switch name {
            case "work-title", "movement-title":
                if title == nil, !value.isEmpty { title = value }
            case "part-name":
                if let id = scorePartID, partNames[id] == nil { partNames[id] = value }
            case "divisions":
                if let d = Double(value), d > 0 { divisions = d }
            case "fifths": fifths = Int(value)
            case "mode": mode = value
            case "key":
                if key == nil, let fifths {
                    key = Key.fromSignature(fifths: fifths, minor: mode == "minor")
                }
            case "beats": beats = Int(value.split(separator: "+").first ?? "")
            case "beat-type": beatType = Int(value)
            case "time":
                if meter == nil, let beats, let beatType { meter = Meter(beats: beats, unit: beatType) }
            case "per-minute":
                if tempo == nil, let value = Double(value), value > 0, path.contains("metronome") { tempo = value }
            case "step", "display-step":
                if inNote { step = value }
            case "alter":
                if inNote { alter = Double(value) ?? 0 }
            case "octave", "display-octave":
                if inNote { octave = Int(value) }
            case "duration":
                let beats = (Double(value) ?? 0) / divisions
                if inNote {
                    duration = beats
                } else if parent == "backup" {
                    cursor = max(cursor - beats, measureStart)
                } else if parent == "forward" {
                    cursor += beats
                    measureEnd = max(measureEnd, cursor)
                }
            case "staff":
                if inNote { staff = Int(value) ?? 1 }
            case "note":
                finishNote()
                inNote = false
            case "measure":
                measureStart = max(measureEnd, cursor)
            case "root-step": harmonyRoot = value
            case "root-alter": harmonyAlter = Int(Double(value) ?? 0)
            case "bass-step": harmonyBass = value
            case "bass-alter": harmonyBassAlter = Int(Double(value) ?? 0)
            case "kind": harmonyKind = value
            case "offset":
                if path.contains("harmony") { harmonyOffset = (Double(value) ?? 0) / divisions }
            case "harmony":
                if let symbol = harmonySymbol() { chords.append(ChordChange(beat: cursor + harmonyOffset, symbol: symbol)) }
            case "direction":
                if let dynamicsVelocity {
                    velocity = dynamicsVelocity
                    self.dynamicsVelocity = nil
                }
            default: break
            }
            text = ""
        }

        private func finishNote() {
            guard !parts.isEmpty, !isGrace else { return }
            let start = isChord ? lastNoteStart : cursor
            if !isChord {
                lastNoteStart = cursor
                cursor += duration
                measureEnd = max(measureEnd, cursor)
            }
            guard !isRest, !isCue, duration > 0, let step, let natural = Pitch.naturals[Character(step.uppercased())],
                  let octave else { return }
            let midi = (octave + 1) * 12 + natural + Int(alter.rounded())
            guard (0...127).contains(midi) else { return }
            let index = parts.count - 1
            if isUnpitched { parts[index].isDrums = true }
            let tieKey = "\(staff)-\(midi)"
            if tieStop, let open = openTies[tieKey], open < parts[index].notes.count,
               abs(parts[index].notes[open].note.end - start) < 1e-3 {
                parts[index].notes[open].note.length += duration
                if !tieStart { openTies[tieKey] = nil }
                return
            }
            parts[index].notes.append((Note(beat: start, length: duration, midi: midi, velocity: velocity), staff))
            if tieStart { openTies[tieKey] = parts[index].notes.count - 1 }
        }

        private func harmonySymbol() -> String? {
            guard let harmonyRoot else { return nil }
            var symbol = harmonyRoot + (harmonyAlter > 0 ? "#" : harmonyAlter < 0 ? "b" : "")
            let kinds: [String: String] = [
                "major": "", "minor": "m", "augmented": "aug", "diminished": "dim", "dominant": "7",
                "major-seventh": "maj7", "minor-seventh": "m7", "diminished-seventh": "dim7",
                "augmented-seventh": "aug7", "half-diminished": "m7b5", "major-minor": "m(maj7)",
                "major-sixth": "6", "minor-sixth": "m6", "dominant-ninth": "9", "major-ninth": "maj9",
                "minor-ninth": "m9", "dominant-11th": "11", "minor-11th": "m11", "dominant-13th": "13",
                "major-13th": "maj13", "minor-13th": "m13", "suspended-second": "sus2",
                "suspended-fourth": "sus4", "power": "5", "none": "",
            ]
            if harmonyKind == "none" { return nil }
            symbol += kinds[harmonyKind] ?? harmonyKindText ?? ""
            if let harmonyBass {
                symbol += "/" + harmonyBass + (harmonyBassAlter > 0 ? "#" : harmonyBassAlter < 0 ? "b" : "")
            }
            return ChordSymbol(symbol) != nil ? symbol : nil
        }
    }
}

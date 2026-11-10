import AppKit
import Arranger
import Foundation
import PianoEngine
import UniformTypeIdentifiers

/// Arranged takes: playing the assistant's take, giving its tracks their sounds, and saving or
/// exporting it.
///
/// A take is written as a MIDI file in which each track meant for one part carries that part's
/// marker, so the engine plays it there whatever the part's key range (see `MidiWriter`). It plays
/// through the same take player as a recorded take, so the score, speed and loop work on it too.
/// Saved, it is the `.mid`, the `.hkpatch` of the sounds, and a `.hktake` with the arrangement
/// itself, so the assistant can open it and change it again.
extension EngineController {
    /// Loads the take into the player if it changed since it was last loaded.
    @discardableResult
    func loadArrangement() -> Bool {
        guard let current = arrangement.current else { return false }
        if arrangement.loadedRevision == arrangement.revision, take.loadedName == current.title { return true }
        if take.isPlaying, let engine = currentEngine { engine.stopSequence() }
        load(takeData: MidiWriter.data(for: current), name: current.title)
        arrangement.loadedRevision = arrangement.revision
        return true
    }

    func playArrangement() {
        guard let engine = currentEngine, loadArrangement() else { return }
        if take.isPlaying { engine.stopSequence() }
        engine.playSequence()
    }

    func stopArrangement() {
        guard let engine = currentEngine, take.isPlaying else { return }
        engine.stopSequence()
    }

    /// A library item by name: exact first, then the one name containing it.
    func libraryItem(named name: String) -> LibraryItem? {
        let items = library.items
        if let exact = items.first(where: { $0.name.caseInsensitiveCompare(name) == .orderedSame }) { return exact }
        let folded = LibrarySearch.fold(name)
        let partial = items.filter { LibrarySearch.fold($0.name).contains(folded) }
        return partial.count == 1 ? partial.first : nil
    }

    /// Gives each track's part its sound and switches the part on. Main goes first, because a
    /// layered preset on Main sets up the other parts too. Returns a line for each part changed.
    func applyArrangementSounds() async throws -> [String] {
        guard let current = arrangement.current else { throw ArrangementModel.ArrangementMissing() }
        var done: [String] = []
        var seen: [KeyboardPart: String] = [:]
        let ordered = current.tracks.sorted { ($0.target == .main ? 0 : 1) < ($1.target == .main ? 0 : 1) }
        for track in ordered {
            guard let part = track.target.keyboardPart else { continue }
            if let other = seen[part], let sound = track.sound, sound.caseInsensitiveCompare(other) != .orderedSame {
                throw ToolProblem("Tracks on the \(part) part ask for two sounds (\(other), \(sound)); a part plays one.")
            }
            if let sound = track.sound {
                guard let item = libraryItem(named: sound) else {
                    throw ToolProblem("There is no preset called \"\(sound)\" (for the track \"\(track.name)\"). Use search_presets.")
                }
                seen[part] = item.name
                if presetName(of: part) != item.name || (part != .main && !model(of: part).layout.enabled) {
                    await load(item, onto: part)
                    done.append("\(part.title): \(item.name)")
                }
            } else if part != .main {
                guard presetName(of: part) != nil else {
                    throw ToolProblem("The \(part) part has no sound yet: give the track \"\(track.name)\" a sound.")
                }
                if !model(of: part).layout.enabled {
                    updateLayout(part) { $0.enabled = true }
                    done.append("\(part.title): on")
                }
            }
        }
        return done
    }

    // MARK: Saving

    /// Saves the take in the takes folder: MIDI, the sounds, and the arrangement. Returns the MIDI file.
    func saveArrangement(named name: String) throws -> URL {
        guard let current = arrangement.current else { throw ArrangementModel.ArrangementMissing() }
        let base = Self.fileName(name.isEmpty ? current.title : name)
        try FileManager.default.createDirectory(at: Self.takesDirectory, withIntermediateDirectories: true)
        let url = Self.takesDirectory.appendingPathComponent(base)
        let midi = url.appendingPathExtension("mid")
        try MidiWriter.data(for: current).write(to: midi, options: .atomic)
        if let patch = currentPatchData() { try patch.write(to: url.appendingPathExtension("hkpatch"), options: .atomic) }
        let encoder = JSONEncoder()
        encoder.outputFormatting = [.prettyPrinted, .sortedKeys]
        try encoder.encode(current).write(to: url.appendingPathExtension("hktake"), options: .atomic)
        arrangement.markSaved(midi)
        arrangement.message = "Saved as \(base).mid"
        return midi
    }

    /// Asks where to write the take's MIDI file, for another program or to share.
    func exportArrangement() {
        guard let current = arrangement.current else { return }
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.midi]
        panel.nameFieldStringValue = Self.fileName(current.title) + ".mid"
        panel.directoryURL = FileManager.default.urls(for: .downloadsDirectory, in: .userDomainMask).first
        guard panel.runModal() == .OK, let url = panel.url else { return }
        do {
            try MidiWriter.data(for: current).write(to: url, options: .atomic)
            arrangement.message = "Exported \(url.lastPathComponent)"
        } catch {
            arrangement.message = "Could not write \(url.lastPathComponent)"
        }
    }

    /// Shows the saved take in Finder.
    func revealArrangement() {
        guard let url = arrangement.savedURL else { return revealTakes() }
        NSWorkspace.shared.activateFileViewerSelecting([url])
    }

    /// A name safe for a file: no slashes or colons, not empty, not too long.
    static func fileName(_ text: String) -> String {
        let cleaned = text.components(separatedBy: CharacterSet(charactersIn: "/:\\\0")).joined(separator: "-")
            .trimmingCharacters(in: .whitespacesAndNewlines)
        return String((cleaned.isEmpty ? "Take" : cleaned).prefix(80))
    }

    /// Opens the arrangement saved beside a take, if there is one.
    func loadArrangement(besideTake url: URL) {
        let file = url.deletingPathExtension().appendingPathExtension("hktake")
        guard let data = try? Data(contentsOf: file),
              let saved = try? JSONDecoder().decode(Arrangement.self, from: data) else { return }
        arrangement.set(saved)
        arrangement.loadedRevision = arrangement.revision
        arrangement.markSaved(url)
    }

    // MARK: Reading MIDI files

    /// A MIDI file as an arrangement: a track for each track and channel in it, drums on channel 10.
    nonisolated static func arrangement(fromMidi data: Data, name: String) -> Arrangement? {
        guard let (notes, info) = EngineHandle.score(of: data), !notes.isEmpty else { return nil }
        var arrangement = Arrangement(title: name)
        if info.has_tempo { arrangement.tempo = info.tempos.0.bpm.rounded() }
        if info.has_meter { arrangement.meter = Meter(beats: Int(info.numerator), unit: Int(info.denominator)) }
        if info.has_key { arrangement.key = Key.fromSignature(fifths: Int(info.fifths), minor: info.minor) }
        var groups: [String: (track: Int32, channel: Int32, notes: [Note])] = [:]
        for note in notes {
            let id = "\(note.track)-\(note.channel)"
            groups[id, default: (note.track, note.channel, [])].notes.append(
                Note(beat: note.beat, length: max(note.length, 1.0 / 32), midi: Int(note.midi), velocity: Int(note.velocity)))
        }
        let ordered = groups.values.sorted { ($0.track, $0.channel) < ($1.track, $1.channel) }
        let channels = Set(ordered.map(\.channel)).count
        for group in ordered {
            let drums = group.channel == 9
            var label = drums ? "Drums" : (ordered.count == 1 ? "Piano" : "Track \(group.track + 1)")
            if channels > 1, !drums, ordered.filter({ $0.track == group.track }).count > 1 { label += " channel \(group.channel + 1)" }
            arrangement.tracks.append(Track(name: label, isDrums: drums, notes: group.notes))
        }
        return arrangement
    }
}

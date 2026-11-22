import AppKit
import PianoEngine
import UniformTypeIdentifiers

/// Recording takes and playing them back.
///
/// A take is saved in `~/Music/Hammerklavier`: the audio and MIDI files, plus a
/// `.hkpatch` holding the sound it was played on, because a MIDI file records
/// only the performance. Opening a take restores that patch, and any other
/// sound can then be chosen before playing it again.
extension EngineController {
    /// Where takes are saved.
    static var takesDirectory: URL {
        DebugLaunchOptions.supportDirectory?.appendingPathComponent("Takes", isDirectory: true)
            ?? FileManager.default.urls(for: .musicDirectory, in: .userDomainMask)[0]
            .appendingPathComponent("Hammerklavier", isDirectory: true)
    }

    private static let takeDateFormat: DateFormatter = {
        let formatter = DateFormatter()
        formatter.dateFormat = "yyyy-MM-dd 'at' HH.mm.ss"
        return formatter
    }()

    func toggleRecording() {
        if takeRecorder == nil {
            startRecording()
        } else {
            stopRecording()
        }
    }

    private func startRecording() {
        guard let engine = currentEngine else { return }
        guard !take.formats.isEmpty else {
            take.message = "Choose a format first"
            return
        }
        do {
            try FileManager.default.createDirectory(at: Self.takesDirectory, withIntermediateDirectories: true)
            let name = "Take \(Self.takeDateFormat.string(from: Date()))"
            // Played to the click, from the bar it starts on (the engine starts a take on one), the
            // take keeps the click's tempo and meter, so it can be shown as a score. Not while the
            // band plays: the engine leaves the band's clock alone then, so the take starts
            // wherever in the bar the band is, and is written in free time like any other.
            let click = practice.saved.metronome && !take.isPlaying && !band.isPlaying
                ? (bpm: Double(band.tempo), beatsPerBar: practice.saved.beatsPerBar) : nil
            takeRecorder = try TakeRecorder(engine: engine, baseURL: Self.takesDirectory.appendingPathComponent(name),
                                            formats: take.formats, click: click)
            take.message = nil
        } catch {
            take.message = "Could not start recording"
        }
    }

    private func stopRecording() {
        guard let recorder = takeRecorder else { return }
        takeRecorder = nil
        let patch = currentPatchData()
        Task { @MainActor [weak self] in
            let saved = await recorder.finish(patch: patch)
            self?.takeFinished(saved)
        }
    }

    private func takeFinished(_ saved: SavedTake?) {
        guard let saved else {
            take.message = "The take could not be saved"
            return
        }
        take.message = saved.droppedFrames > 0 ? "Saved, with a gap: writing fell behind" : "Saved"
        if saved.formats.midi, let data = try? Data(contentsOf: saved.midiURL) {
            load(takeData: data, name: saved.baseURL.lastPathComponent)
        }
    }

    /// The sound being played, as a preset file.
    func currentPatchData() -> Data? {
        let patch = UserPreset(name: presetName, parameters: mainValues(), parts: currentPatches(), morph: morph,
                               voicing: voicing.patchVoicing(of: .main))
        return try? JSONEncoder().encode(patch)
    }

    func load(takeData data: Data, name: String) {
        guard let engine = currentEngine else { return }
        if engine.loadSequence(data) {
            take.loadedName = name
            score.load(data, name: name)
            practice.takeLoaded(length: engine.playerStatus().length_seconds)
        } else {
            take.message = "That is not a MIDI file"
        }
    }

    func togglePlayback() {
        guard let engine = currentEngine else { return }
        if take.isPlaying {
            engine.stopSequence()
        } else {
            engine.playSequence()
        }
    }

    /// Opens a MIDI file, with the patch saved beside it if there is one.
    func openTake() {
        let panel = NSOpenPanel()
        panel.directoryURL = Self.takesDirectory
        panel.allowedContentTypes = [.midi]
        panel.allowsMultipleSelection = false
        guard panel.runModal() == .OK, let url = panel.url, let data = try? Data(contentsOf: url) else { return }
        load(takeData: data, name: url.deletingPathExtension().lastPathComponent)
        loadArrangement(besideTake: url)
        let patchURL = url.deletingPathExtension().appendingPathExtension("hkpatch")
        if let patchData = try? Data(contentsOf: patchURL),
           let patch = try? JSONDecoder().decode(UserPreset.self, from: patchData) {
            load(patch: patch)
        }
    }

    /// Shows the saved takes in Finder.
    func revealTakes() {
        try? FileManager.default.createDirectory(at: Self.takesDirectory, withIntermediateDirectories: true)
        NSWorkspace.shared.open(Self.takesDirectory)
    }

    /// Reports the transport to the UI, from the monitoring poll.
    func pollTakes(engine: EngineHandle) {
        let player = engine.playerStatus()
        let isRecording = takeRecorder != nil
        let frames = isRecording ? engine.captureStatus().frames : 0
        take.update(isRecording: isRecording, isPlaying: player.playing,
                    seconds: isRecording ? Double(frames) / engine.sampleRate : player.position_seconds,
                    loadedLength: player.length_seconds)
    }
}

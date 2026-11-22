import AppKit
import Foundation
import Observation
import PianoEngine
import UniformTypeIdentifiers

/// Dream: slow music that plays itself on the band's parts, for listening or for sleep.
///
/// Choose a mood and press Play. The engine makes the piece as it goes: short phrases that repeat
/// at different lengths over a slowly moving pad, with surroundings of its own. It goes on until
/// stopped, or fades out after a timer. The same seed plays the same piece, and New Piece picks
/// another one. The keyboard stays on your own sound, so you can play along.
@MainActor
@Observable
package final class DreamModel {
    package struct Mood: Identifiable {
        package let index: Int
        package let name: String
        package let description: String
        /// Where its music comes from ("Hindustani raga"); empty for the first moods.
        package let tradition: String
        /// Its drum cycle ("Keherwa, 8 beats"), or empty.
        package let cycle: String
        /// The tuning its parts are given (an index of the temperament parameter), 0 for theirs.
        package let temperament: Int
        /// Drone music: no chord changes, and home never wanders.
        package let still: Bool
        package var id: Int { index }
    }

    /// A scale that can take the place of a mood's own: the Western and jazz scales. Index 0 is the mood's own.
    package struct Scale: Identifiable {
        package let index: Int
        package let name: String
        package let family: String
        /// Its notes as semitones above home, a bit each; 0 for the mood's own.
        package let notes: UInt32
        package var id: Int { index }
    }

    /// One step of the scale playing, at its true pitch.
    package struct Degree: Equatable {
        package let semitones: Int
        /// Above home as tuned: Rast's third is 350.
        package let cents: Double
        /// Coming down through it; equal to `cents` unless the step changes.
        package let downCents: Double
        package let skipped: Bool
        package let dwell: Bool
    }

    /// What the player chose, kept between launches.
    package struct Saved: Codable, Equatable {
        package var mood = 0
        package var key = 0
        package var density: Float = 0.5
        package var minutes = 0
        package var seed: UInt32 = 1
        package var tuning = Tuning.concert
        package var beat = Beat.off
        package var listen: Set<Listen> = [.makeRoom, .waitForMe, .echoMe]
        /// A scale of `scales` in place of the mood's own; 0 keeps it.
        package var scale = 0

        package init() {}

        /// Settings saved before a field existed keep its default.
        package init(from decoder: Decoder) throws {
            let c = try decoder.container(keyedBy: CodingKeys.self)
            mood = try c.decodeIfPresent(Int.self, forKey: .mood) ?? 0
            key = try c.decodeIfPresent(Int.self, forKey: .key) ?? 0
            density = try c.decodeIfPresent(Float.self, forKey: .density) ?? 0.5
            minutes = try c.decodeIfPresent(Int.self, forKey: .minutes) ?? 0
            seed = try c.decodeIfPresent(UInt32.self, forKey: .seed) ?? 1
            tuning = try c.decodeIfPresent(Tuning.self, forKey: .tuning) ?? .concert
            beat = try c.decodeIfPresent(Beat.self, forKey: .beat) ?? .off
            listen = try c.decodeIfPresent(Set<Listen>.self, forKey: .listen) ?? Saved().listen
            scale = try c.decodeIfPresent(Int.self, forKey: .scale) ?? 0
        }
    }

    /// The dream's tuning. 174 Hz is a home of its own: F, tuned so that F below middle C is 174 Hz.
    package enum Tuning: Int, Codable, CaseIterable {
        case concert, verdi, hz174

        package var title: String {
            switch self {
            case .concert: "440 Hz"
            case .verdi: "432 Hz"
            case .hz174: "174 Hz"
            }
        }

        /// A4 for this tuning.
        package var a4: Float {
            switch self {
            case .concert: 440
            case .verdi: 432
            // F3 is 16 semitones under A4.
            case .hz174: 174 * pow(2, Float(16) / 12)
            }
        }

        /// The key it fixes, if any.
        package var key: Int? { self == .hz174 ? 5 : nil }
    }

    /// A binaural beat: a tone in each ear, this far apart. Headphones only.
    package enum Beat: Int, Codable, CaseIterable {
        case off, delta, theta, alpha

        package var title: String {
            switch self {
            case .off: "Off"
            case .delta: "Delta · 2 Hz"
            case .theta: "Theta · 6 Hz"
            case .alpha: "Alpha · 10 Hz"
            }
        }

        package var hz: Float { [0, 2, 6, 10][rawValue] }
    }

    /// How it answers you at the keyboard. Each is a switch of its own.
    package enum Listen: String, Codable, CaseIterable, Identifiable {
        case makeRoom, waitForMe, followChords, echoMe, rightNotes

        package var id: String { rawValue }

        package var title: String {
            switch self {
            case .makeRoom: "Make room"
            case .waitForMe: "Wait for me"
            case .followChords: "Follow my chords"
            case .echoMe: "Echo me"
            case .rightNotes: "Only right notes"
            }
        }

        package var symbol: String {
            switch self {
            case .makeRoom: "arrow.down.right.and.arrow.up.left"
            case .waitForMe: "pause"
            case .followChords: "pianokeys"
            case .echoMe: "repeat"
            case .rightNotes: "checkmark"
            }
        }

        package var help: String {
            switch self {
            case .makeRoom: "Its melodies and sparkles play softer while you play, and come back when you stop."
            case .waitForMe: "The chord waits while you play, so you are not left on the wrong one."
            case .followChords: "Hold a chord of the key and the dream moves to it."
            case .echoMe: "Play a few notes and pause: they come back in its loops, in its own sound, drawn in green."
            case .rightNotes: "Every key plays a note of the dream's scale: a wrong key plays its nearest neighbour."
            }
        }

        package var flag: UInt32 {
            switch self {
            case .makeRoom: HK_DREAM_MAKE_ROOM.rawValue
            case .waitForMe: HK_DREAM_WAIT_FOR_ME.rawValue
            case .followChords: HK_DREAM_FOLLOW_CHORDS.rawValue
            case .echoMe: HK_DREAM_ECHO_ME.rawValue
            case .rightNotes: HK_DREAM_RIGHT_NOTES.rawValue
            }
        }
    }

    /// A piece the player kept: everything needed to hear it again.
    package struct Piece: Codable, Identifiable, Equatable {
        package var id = UUID()
        package var name: String
        package var mood: Int
        package var key: Int
        package var density: Float
        package var tuning: Tuning
        package var beat: Beat
        package var seed: UInt32
        /// Optional, so pieces kept before scales existed still load.
        package var scale: Int?

        package func matches(_ saved: Saved) -> Bool {
            mood == saved.mood && seed == saved.seed && key == saved.key && tuning == saved.tuning
                && (scale ?? 0) == saved.scale
        }
    }

    /// The timer's choices in minutes; 0 goes on until stopped.
    package static let timers = [0, 30, 60, 90]
    package static let keyNames = ["C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]
    /// How long Stop takes to fade out.
    package static let fadeSeconds: Float = 8

    package let moods: [Mood]
    package let scales: [Scale]
    /// Whether settings saved by an earlier run were found at launch: false the first time.
    package private(set) var isRestored = false

    package private(set) var saved = Saved() {
        didSet {
            if let data = try? JSONEncoder().encode(saved) { UserDefaults.standard.set(data, forKey: Self.savedKey) }
        }
    }

    package private(set) var pieces: [Piece] = [] {
        didSet {
            if let data = try? JSONEncoder().encode(pieces) { UserDefaults.standard.set(data, forKey: Self.piecesKey) }
        }
    }

    package private(set) var isPlaying = false
    package private(set) var isEnding = false
    /// Home now: the key asked for, or a neighbour it has wandered to for a while. -1 when stopped.
    package private(set) var home = -1
    /// True while the parts are being set up, which can take a moment for a piano.
    package private(set) var isStarting = false
    /// Whole seconds since it started. Whole, so the page redraws once a second rather than every frame.
    package private(set) var seconds = 0
    /// The chord the pad holds, a bit per pitch class from C, and its root; 0 and -1 when stopped.
    package private(set) var chordNotes: UInt32 = 0
    package private(set) var chordRoot = -1
    /// Which of its mood's two modes this piece plays in.
    package private(set) var mode = 0
    /// The mode in its key, as pitch classes.
    package private(set) var scaleNotes: UInt32 = 0
    /// Its chord, phrase and what comes next as notes, for the chord name and the fretboard. Set
    /// only when it changes, so they redraw as a note or chord begins, not every poll.
    package private(set) var nowPlaying = DreamNotes()

    /// What it plays now and next, read every poll for the timeline. Not observed: the timeline
    /// redraws itself every frame, and nothing else should.
    @ObservationIgnored package private(set) var events: [hk_dream_event] = []
    /// The dream's clock when `events` was read, and when that was.
    @ObservationIgnored package private(set) var eventsClock: Double = 0
    @ObservationIgnored package private(set) var eventsReadAt = Date.distantPast
    @ObservationIgnored private var eventBuffer = [hk_dream_event](repeating: hk_dream_event(), count: 128)

    /// The dream's clock now, between polls.
    package func clock(at date: Date) -> Double { eventsClock + min(max(date.timeIntervalSince(eventsReadAt), 0), 0.25) }

    /// Called as it starts: the band's parts now hold the dream's sounds.
    @ObservationIgnored package var onPlay: (() -> Void)?
    @ObservationIgnored private weak var engine: EngineHandle?

    private static let savedKey = "dreamSettings"
    private static let piecesKey = "dreamPieces"

    package init() {
        moods = (0..<Int(hk_dream_mood_count())).compactMap { index in
            var info = hk_dream_mood_info()
            guard hk_dream_get_mood(Int32(index), &info) else { return nil }
            return Mood(index: index, name: String(cString: info.name), description: String(cString: info.description),
                        tradition: info.tradition.map { String(cString: $0) } ?? "",
                        cycle: info.cycle.map { String(cString: $0) } ?? "",
                        temperament: Int(info.temperament), still: info.still)
        }
        scales = (0..<Int(hk_dream_scale_count())).compactMap { index in
            var info = hk_dream_scale_info()
            guard hk_dream_get_scale(Int32(index), &info) else { return nil }
            return Scale(index: index, name: String(cString: info.name), family: String(cString: info.family), notes: info.notes)
        }
        if let data = UserDefaults.standard.data(forKey: Self.savedKey),
           let loaded = try? JSONDecoder().decode(Saved.self, from: data) {
            saved = loaded
            isRestored = true
        }
        if let data = UserDefaults.standard.data(forKey: Self.piecesKey),
           let loaded = try? JSONDecoder().decode([Piece].self, from: data) {
            pieces = loaded
        }
    }

    /// The key it plays in: the one chosen, unless the tuning fixes one.
    package var key: Int { saved.tuning.key ?? saved.key }

    /// What this piece is made of, such as "Midnight Felt, Velvet Pad and Tiny Chimes, in rain on the roof".
    package var pieceDescription: String {
        var buffer = [CChar](repeating: 0, count: 256)
        hk_dream_describe(Int32(saved.mood), saved.seed, &buffer, Int32(buffer.count))
        return String(cString: buffer)
    }

    /// The kept piece this is, if it is one.
    package var currentPiece: Piece? { pieces.first { $0.matches(saved) } }

    /// A name for a piece about to be kept: its mood, its key and its number.
    package var suggestedName: String {
        "\(mood?.name ?? "Dream") in \(Self.keyNames[key]) · \(saved.seed % 10000)"
    }

    // MARK: Pieces

    package func keep(named name: String) {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        let piece = Piece(name: trimmed.isEmpty ? suggestedName : String(trimmed.prefix(40)), mood: saved.mood,
                          key: saved.key, density: saved.density, tuning: saved.tuning, beat: saved.beat, seed: saved.seed,
                          scale: saved.scale == 0 ? nil : saved.scale)
        pieces.removeAll { $0.matches(saved) }
        pieces.append(piece)
    }

    /// Plays a kept piece from its beginning, as it was kept.
    package func load(_ piece: Piece) {
        saved.mood = piece.mood
        saved.key = piece.key
        saved.density = piece.density
        saved.tuning = piece.tuning
        saved.beat = piece.beat
        saved.seed = piece.seed
        saved.scale = piece.scale ?? 0
        apply()
        if isPlaying && !isEnding { start() }
    }

    package func forget(_ piece: Piece) { pieces.removeAll { $0.id == piece.id } }

    package var mood: Mood? { moods.indices.contains(saved.mood) ? moods[saved.mood] : moods.first }

    /// Minutes left on the timer, or nil if it goes on.
    package var remainingSeconds: Int? {
        saved.minutes > 0 && isPlaying ? max(saved.minutes * 60 - seconds, 0) : nil
    }

    // MARK: Choices

    package func setTuning(_ tuning: Tuning) {
        saved.tuning = tuning
        apply()
    }

    /// Taken up at the next chord, as a key is.
    package func setScale(_ index: Int) {
        guard scales.indices.contains(index) else { return }
        saved.scale = index
        apply()
    }

    /// The scale chosen, nil for the mood's own.
    package var scale: Scale? { saved.scale > 0 && scales.indices.contains(saved.scale) ? scales[saved.scale] : nil }

    /// The seven steps of what plays: the scale chosen, or the mood's mode for this piece, at their
    /// true pitch in the mood's tuning.
    package var degrees: [Degree] {
        var buffer = [hk_dream_degree](repeating: hk_dream_degree(), count: 8)
        let count = Int(hk_dream_get_degrees(Int32(saved.mood), Int32(mode), Int32(saved.scale), &buffer, 8))
        return buffer.prefix(count).map {
            Degree(semitones: Int($0.semitones), cents: Double($0.cents), downCents: Double($0.down_cents),
                   skipped: $0.skipped, dwell: $0.dwell)
        }
    }

    package func setBeat(_ beat: Beat) {
        saved.beat = beat
        apply()
    }

    package func isListening(_ listen: Listen) -> Bool { saved.listen.contains(listen) }

    package func toggle(_ listen: Listen) {
        if saved.listen.contains(listen) { saved.listen.remove(listen) } else { saved.listen.insert(listen) }
        apply()
    }

    /// Puts back settings taken earlier (the assistant's Undo this turn). A playing dream in another
    /// mood or piece starts again in the one restored.
    package func restoreSettings(_ settings: Saved) {
        guard settings != saved else { return }
        let restarts = settings.mood != saved.mood || settings.seed != saved.seed
        saved = settings
        apply()
        if restarts, isPlaying, !isEnding { start() }
    }

    /// A new mood needs new sounds, so a playing dream starts again in it.
    package func choose(mood: Int) {
        guard moods.indices.contains(mood), mood != saved.mood else { return }
        saved.mood = mood
        apply()
        if isPlaying && !isEnding { start() }
    }

    /// Taken up at the next chord.
    package func choose(key: Int) {
        saved.key = ((key % 12) + 12) % 12
        apply()
    }

    package func setDensity(_ value: Float) {
        saved.density = min(max(value, 0), 1)
        apply()
    }

    /// Counted from when it started, so a timer set late can end it straight away.
    package func setMinutes(_ minutes: Int) {
        saved.minutes = max(minutes, 0)
        apply()
    }

    /// Another piece in the same mood. A playing dream starts it at once.
    package func newPiece() {
        saved.seed = UInt32.random(in: 1...UInt32.max)
        apply()
        if isPlaying && !isEnding { start() }
    }

    // MARK: Playing

    /// Starts, or fades out if it is playing; a second press while fading stops it at once.
    package func togglePlay() {
        guard let engine, !isStarting else { return }
        if isPlaying {
            if isEnding { stop() } else { hk_engine_dream_end(engine.pointer, Self.fadeSeconds) }
            return
        }
        start()
    }

    package func stop() {
        guard let engine else { return }
        hk_engine_dream_stop(engine.pointer)
    }

    private func start() {
        guard let engine, !isStarting else { return }
        apply()
        isStarting = true
        onPlay?()
        // Setting up the parts can build a piano model: away from the main thread, like the band.
        Task.detached { [weak self] in
            hk_engine_dream_play(engine.pointer)
            await self?.finishedStarting()
        }
    }

    private func finishedStarting() { isStarting = false }

    // MARK: Engine

    /// Gives the model an engine. Its settings are sent again, because a new engine starts blank.
    @discardableResult
    package func attach(_ engine: EngineHandle) -> Bool {
        guard self.engine !== engine else { return false }
        self.engine = engine
        apply()
        return true
    }

    /// In a mood that breathes: true while the pad swells (breathe in), false while it falls; nil otherwise.
    package private(set) var breathingIn: Bool?
    @ObservationIgnored private var lastBreath: Float = -1

    /// Follows the breath's direction. Polls can read one block's value twice, so only a real move counts.
    private func updateBreath(_ breath: Float) {
        guard breath >= 0 else {
            lastBreath = -1
            if breathingIn != nil { breathingIn = nil }
            return
        }
        defer { if lastBreath < 0 || abs(breath - lastBreath) > 0.002 { lastBreath = breath } }
        guard lastBreath >= 0, abs(breath - lastBreath) > 0.002 else { return }
        let rising = breath > lastBreath
        if breathingIn != rising { breathingIn = rising }
    }

    /// One monitoring tick. Every write is guarded: the poll runs sixty times a second.
    package func update(from engine: EngineHandle) {
        var status = hk_dream_status()
        hk_engine_dream_get_status(engine.pointer, &status)
        if isPlaying != status.playing { isPlaying = status.playing }
        if isEnding != status.ending { isEnding = status.ending }
        let whole = status.playing ? Int(status.seconds) : 0
        if seconds != whole { seconds = whole }
        if chordNotes != status.chord_notes { chordNotes = status.chord_notes }
        if chordRoot != Int(status.chord_root) { chordRoot = Int(status.chord_root) }
        if scaleNotes != status.scale_notes { scaleNotes = status.scale_notes }
        if home != Int(status.home) { home = Int(status.home) }
        if mode != Int(status.mode) { mode = Int(status.mode) }
        updateBreath(status.playing && !status.ending ? status.breath : -1)
        if status.playing {
            var now = 0.0
            let count = Int(hk_engine_dream_get_events(engine.pointer, &eventBuffer, Int32(eventBuffer.count), &now))
            events = Array(eventBuffer.prefix(count))
            eventsClock = now
            eventsReadAt = Date()
            let reading = DreamNotes.read(events: events, now: now, chordRoot: chordRoot, chordNotes: chordNotes,
                                          upcomingCount: DreamNotes.upcomingCount)
            if nowPlaying != reading { nowPlaying = reading }
        } else {
            if !events.isEmpty { events = [] }
            if nowPlaying != DreamNotes() { nowPlaying = DreamNotes() }
        }
    }

    /// The settings the engine plays this piece with.
    private var engineSettings: hk_dream_settings {
        hk_dream_settings(mood: Int32(saved.mood), key: Int32(key), density: saved.density,
                          minutes: Float(saved.minutes), seed: saved.seed,
                          a4_hz: saved.tuning.a4, beat_hz: saved.beat.hz,
                          listen: saved.listen.reduce(0) { $0 | $1.flag }, scale: Int32(saved.scale))
    }

    private func apply() {
        guard let engine else { return }
        var settings = engineSettings
        hk_engine_dream_set_settings(engine.pointer, &settings)
    }

    // MARK: Export

    /// The lengths a piece can be saved at, in minutes.
    package static let exportLengths = [10, 30, 60, 90]
    /// Where the save panel opens; each app sets its own.
    @ObservationIgnored package var exportFolder = FileManager.default.homeDirectoryForCurrentUser.appendingPathComponent("Music")
    /// How far an export has got, 0...1, or nil when none is running.
    package private(set) var exportProgress: Double?
    @ObservationIgnored private var exportJob: DreamExport?

    /// Saves this piece to an audio file, ending with the timer's fade. It renders on an engine of
    /// its own, several times faster than it plays, so the dream playing now carries on.
    package func export(minutes: Int) {
        guard exportJob == nil else { return }
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.mpeg4Audio]
        panel.nameFieldStringValue = "\(suggestedName.replacingOccurrences(of: "·", with: "-")) - \(minutes) min.m4a"
        let folder = exportFolder
        try? FileManager.default.createDirectory(at: folder, withIntermediateDirectories: true)
        panel.directoryURL = folder
        guard panel.runModal() == .OK, let url = panel.url else { return }

        var settings = engineSettings
        settings.minutes = Float(minutes)
        settings.listen = 0
        let job = DreamExport()
        exportJob = job
        exportProgress = 0
        Task.detached { [weak self] in
            let saved = job.render(settings: settings, seconds: Double(minutes) * 60, to: url) { progress in
                Task { @MainActor in self?.exportProgress = progress }
            }
            await self?.finishedExport(saved ? url : nil)
        }
    }

    package func cancelExport() { exportJob?.cancel() }

    private func finishedExport(_ url: URL?) {
        exportJob = nil
        exportProgress = nil
        if let url { NSWorkspace.shared.activateFileViewerSelecting([url]) }
    }
}

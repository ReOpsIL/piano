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
final class DreamModel {
    struct Mood: Identifiable {
        let index: Int
        let name: String
        let description: String
        var id: Int { index }
    }

    /// What the player chose, kept between launches.
    struct Saved: Codable, Equatable {
        var mood = 0
        var key = 0
        var density: Float = 0.5
        var minutes = 0
        var seed: UInt32 = 1
        var tuning = Tuning.concert
        var beat = Beat.off
        var listen: Set<Listen> = [.makeRoom, .waitForMe, .echoMe]

        init() {}

        /// Settings saved before a field existed keep its default.
        init(from decoder: Decoder) throws {
            let c = try decoder.container(keyedBy: CodingKeys.self)
            mood = try c.decodeIfPresent(Int.self, forKey: .mood) ?? 0
            key = try c.decodeIfPresent(Int.self, forKey: .key) ?? 0
            density = try c.decodeIfPresent(Float.self, forKey: .density) ?? 0.5
            minutes = try c.decodeIfPresent(Int.self, forKey: .minutes) ?? 0
            seed = try c.decodeIfPresent(UInt32.self, forKey: .seed) ?? 1
            tuning = try c.decodeIfPresent(Tuning.self, forKey: .tuning) ?? .concert
            beat = try c.decodeIfPresent(Beat.self, forKey: .beat) ?? .off
            listen = try c.decodeIfPresent(Set<Listen>.self, forKey: .listen) ?? Saved().listen
        }
    }

    /// The dream's tuning. 174 Hz is a home of its own: F, tuned so that F below middle C is 174 Hz.
    enum Tuning: Int, Codable, CaseIterable {
        case concert, verdi, hz174

        var title: String {
            switch self {
            case .concert: "440 Hz"
            case .verdi: "432 Hz"
            case .hz174: "174 Hz"
            }
        }

        /// A4 for this tuning.
        var a4: Float {
            switch self {
            case .concert: 440
            case .verdi: 432
            // F3 is 16 semitones under A4.
            case .hz174: 174 * pow(2, Float(16) / 12)
            }
        }

        /// The key it fixes, if any.
        var key: Int? { self == .hz174 ? 5 : nil }
    }

    /// A binaural beat: a tone in each ear, this far apart. Headphones only.
    enum Beat: Int, Codable, CaseIterable {
        case off, delta, theta, alpha

        var title: String {
            switch self {
            case .off: "Off"
            case .delta: "Delta · 2 Hz"
            case .theta: "Theta · 6 Hz"
            case .alpha: "Alpha · 10 Hz"
            }
        }

        var hz: Float { [0, 2, 6, 10][rawValue] }
    }

    /// How it answers you at the keyboard. Each is a switch of its own.
    enum Listen: String, Codable, CaseIterable, Identifiable {
        case makeRoom, waitForMe, followChords, echoMe, rightNotes

        var id: String { rawValue }

        var title: String {
            switch self {
            case .makeRoom: "Make room"
            case .waitForMe: "Wait for me"
            case .followChords: "Follow my chords"
            case .echoMe: "Echo me"
            case .rightNotes: "Only right notes"
            }
        }

        var symbol: String {
            switch self {
            case .makeRoom: "arrow.down.right.and.arrow.up.left"
            case .waitForMe: "pause"
            case .followChords: "pianokeys"
            case .echoMe: "repeat"
            case .rightNotes: "checkmark"
            }
        }

        var help: String {
            switch self {
            case .makeRoom: "Its melodies and sparkles play softer while you play, and come back when you stop."
            case .waitForMe: "The chord waits while you play, so you are not left on the wrong one."
            case .followChords: "Hold a chord of the key and the dream moves to it."
            case .echoMe: "Play a few notes and pause: they come back in its loops, in its own sound, drawn in green."
            case .rightNotes: "Every key plays a note of the dream's scale: a wrong key plays its nearest neighbour."
            }
        }

        var flag: UInt32 {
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
    struct Piece: Codable, Identifiable, Equatable {
        var id = UUID()
        var name: String
        var mood: Int
        var key: Int
        var density: Float
        var tuning: Tuning
        var beat: Beat
        var seed: UInt32

        func matches(_ saved: Saved) -> Bool {
            mood == saved.mood && seed == saved.seed && key == saved.key && tuning == saved.tuning
        }
    }

    /// The timer's choices in minutes; 0 goes on until stopped.
    static let timers = [0, 30, 60, 90]
    static let keyNames = BandModel.noteNames
    /// How long Stop takes to fade out.
    static let fadeSeconds: Float = 8

    let moods: [Mood]

    private(set) var saved = Saved() {
        didSet {
            if let data = try? JSONEncoder().encode(saved) { UserDefaults.standard.set(data, forKey: Self.savedKey) }
        }
    }

    private(set) var pieces: [Piece] = [] {
        didSet {
            if let data = try? JSONEncoder().encode(pieces) { UserDefaults.standard.set(data, forKey: Self.piecesKey) }
        }
    }

    private(set) var isPlaying = false
    private(set) var isEnding = false
    /// Home now: the key asked for, or a neighbour it has wandered to for a while. -1 when stopped.
    private(set) var home = -1
    /// True while the parts are being set up, which can take a moment for a piano.
    private(set) var isStarting = false
    /// Whole seconds since it started. Whole, so the page redraws once a second rather than every frame.
    private(set) var seconds = 0
    /// The chord the pad holds, a bit per pitch class from C, and its root; 0 and -1 when stopped.
    private(set) var chordNotes: UInt32 = 0
    private(set) var chordRoot = -1
    /// The mode in its key, as pitch classes.
    private(set) var scaleNotes: UInt32 = 0
    /// Its chord, phrase and what comes next as notes, for the chord name and the fretboard. Set
    /// only when it changes, so they redraw as a note or chord begins, not every poll.
    private(set) var nowPlaying = DreamNotes()

    /// What it plays now and next, read every poll for the timeline. Not observed: the timeline
    /// redraws itself every frame, and nothing else should.
    @ObservationIgnored private(set) var events: [hk_dream_event] = []
    /// The dream's clock when `events` was read, and when that was.
    @ObservationIgnored private(set) var eventsClock: Double = 0
    @ObservationIgnored private(set) var eventsReadAt = Date.distantPast
    @ObservationIgnored private var eventBuffer = [hk_dream_event](repeating: hk_dream_event(), count: 128)

    /// The dream's clock now, between polls.
    func clock(at date: Date) -> Double { eventsClock + min(max(date.timeIntervalSince(eventsReadAt), 0), 0.25) }

    /// Called as it starts: the band's parts now hold the dream's sounds.
    @ObservationIgnored var onPlay: (() -> Void)?
    @ObservationIgnored private weak var engine: EngineHandle?

    private static let savedKey = "dreamSettings"
    private static let piecesKey = "dreamPieces"

    init() {
        moods = (0..<Int(hk_dream_mood_count())).compactMap { index in
            var info = hk_dream_mood_info()
            guard hk_dream_get_mood(Int32(index), &info) else { return nil }
            return Mood(index: index, name: String(cString: info.name), description: String(cString: info.description))
        }
        if let data = UserDefaults.standard.data(forKey: Self.savedKey),
           let loaded = try? JSONDecoder().decode(Saved.self, from: data) {
            saved = loaded
        }
        if let data = UserDefaults.standard.data(forKey: Self.piecesKey),
           let loaded = try? JSONDecoder().decode([Piece].self, from: data) {
            pieces = loaded
        }
    }

    /// The key it plays in: the one chosen, unless the tuning fixes one.
    var key: Int { saved.tuning.key ?? saved.key }

    /// What this piece is made of, such as "Midnight Felt, Velvet Pad and Tiny Chimes, in rain on the roof".
    var pieceDescription: String {
        var buffer = [CChar](repeating: 0, count: 256)
        hk_dream_describe(Int32(saved.mood), saved.seed, &buffer, Int32(buffer.count))
        return String(cString: buffer)
    }

    /// The kept piece this is, if it is one.
    var currentPiece: Piece? { pieces.first { $0.matches(saved) } }

    /// A name for a piece about to be kept: its mood, its key and its number.
    var suggestedName: String {
        "\(mood?.name ?? "Dream") in \(Self.keyNames[key]) · \(saved.seed % 10000)"
    }

    // MARK: Pieces

    func keep(named name: String) {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        let piece = Piece(name: trimmed.isEmpty ? suggestedName : String(trimmed.prefix(40)), mood: saved.mood,
                          key: saved.key, density: saved.density, tuning: saved.tuning, beat: saved.beat, seed: saved.seed)
        pieces.removeAll { $0.matches(saved) }
        pieces.append(piece)
    }

    /// Plays a kept piece from its beginning, as it was kept.
    func load(_ piece: Piece) {
        saved.mood = piece.mood
        saved.key = piece.key
        saved.density = piece.density
        saved.tuning = piece.tuning
        saved.beat = piece.beat
        saved.seed = piece.seed
        apply()
        if isPlaying && !isEnding { start() }
    }

    func forget(_ piece: Piece) { pieces.removeAll { $0.id == piece.id } }

    var mood: Mood? { moods.indices.contains(saved.mood) ? moods[saved.mood] : moods.first }

    /// Minutes left on the timer, or nil if it goes on.
    var remainingSeconds: Int? {
        saved.minutes > 0 && isPlaying ? max(saved.minutes * 60 - seconds, 0) : nil
    }

    // MARK: Choices

    func setTuning(_ tuning: Tuning) {
        saved.tuning = tuning
        apply()
    }

    func setBeat(_ beat: Beat) {
        saved.beat = beat
        apply()
    }

    func isListening(_ listen: Listen) -> Bool { saved.listen.contains(listen) }

    func toggle(_ listen: Listen) {
        if saved.listen.contains(listen) { saved.listen.remove(listen) } else { saved.listen.insert(listen) }
        apply()
    }

    /// Puts back settings taken earlier (the assistant's Undo this turn). A playing dream in another
    /// mood or piece starts again in the one restored.
    func restoreSettings(_ settings: Saved) {
        guard settings != saved else { return }
        let restarts = settings.mood != saved.mood || settings.seed != saved.seed
        saved = settings
        apply()
        if restarts, isPlaying, !isEnding { start() }
    }

    /// A new mood needs new sounds, so a playing dream starts again in it.
    func choose(mood: Int) {
        guard moods.indices.contains(mood), mood != saved.mood else { return }
        saved.mood = mood
        apply()
        if isPlaying && !isEnding { start() }
    }

    /// Taken up at the next chord.
    func choose(key: Int) {
        saved.key = ((key % 12) + 12) % 12
        apply()
    }

    func setDensity(_ value: Float) {
        saved.density = min(max(value, 0), 1)
        apply()
    }

    /// Counted from when it started, so a timer set late can end it straight away.
    func setMinutes(_ minutes: Int) {
        saved.minutes = max(minutes, 0)
        apply()
    }

    /// Another piece in the same mood. A playing dream starts it at once.
    func newPiece() {
        saved.seed = UInt32.random(in: 1...UInt32.max)
        apply()
        if isPlaying && !isEnding { start() }
    }

    // MARK: Playing

    /// Starts, or fades out if it is playing; a second press while fading stops it at once.
    func togglePlay() {
        guard let engine, !isStarting else { return }
        if isPlaying {
            if isEnding { stop() } else { hk_engine_dream_end(engine.pointer, Self.fadeSeconds) }
            return
        }
        start()
    }

    func stop() {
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
    func attach(_ engine: EngineHandle) -> Bool {
        guard self.engine !== engine else { return false }
        self.engine = engine
        apply()
        return true
    }

    /// In a mood that breathes: true while the pad swells (breathe in), false while it falls; nil otherwise.
    private(set) var breathingIn: Bool?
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
    func update(from engine: EngineHandle) {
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
        updateBreath(status.playing && !status.ending ? status.breath : -1)
        if status.playing {
            var now = 0.0
            let count = Int(hk_engine_dream_get_events(engine.pointer, &eventBuffer, Int32(eventBuffer.count), &now))
            events = Array(eventBuffer.prefix(count))
            eventsClock = now
            eventsReadAt = Date()
            let reading = DreamNotes.read(events: events, now: now, chordRoot: chordRoot, chordNotes: chordNotes,
                                          upcomingCount: FretboardModel.upcomingCount)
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
                          listen: saved.listen.reduce(0) { $0 | $1.flag })
    }

    private func apply() {
        guard let engine else { return }
        var settings = engineSettings
        hk_engine_dream_set_settings(engine.pointer, &settings)
    }

    // MARK: Export

    /// The lengths a piece can be saved at, in minutes.
    static let exportLengths = [10, 30, 60, 90]
    /// How far an export has got, 0...1, or nil when none is running.
    private(set) var exportProgress: Double?
    @ObservationIgnored private var exportJob: DreamExport?

    /// Saves this piece to an audio file, ending with the timer's fade. It renders on an engine of
    /// its own, several times faster than it plays, so the dream playing now carries on.
    func export(minutes: Int) {
        guard exportJob == nil else { return }
        let panel = NSSavePanel()
        panel.allowedContentTypes = [.mpeg4Audio]
        panel.nameFieldStringValue = "\(suggestedName.replacingOccurrences(of: "·", with: "-")) - \(minutes) min.m4a"
        let folder = EngineController.takesDirectory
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

    func cancelExport() { exportJob?.cancel() }

    private func finishedExport(_ url: URL?) {
        exportJob = nil
        exportProgress = nil
        if let url { NSWorkspace.shared.activateFileViewerSelecting([url]) }
    }
}

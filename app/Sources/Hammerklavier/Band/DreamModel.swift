import Foundation
import Observation
import PianoEngine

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
        if status.playing {
            var now = 0.0
            let count = Int(hk_engine_dream_get_events(engine.pointer, &eventBuffer, Int32(eventBuffer.count), &now))
            events = Array(eventBuffer.prefix(count))
            eventsClock = now
            eventsReadAt = Date()
        } else if !events.isEmpty {
            events = []
        }
    }

    private func apply() {
        guard let engine else { return }
        var settings = hk_dream_settings(mood: Int32(saved.mood), key: Int32(key), density: saved.density,
                                         minutes: Float(saved.minutes), seed: saved.seed,
                                         a4_hz: saved.tuning.a4, beat_hz: saved.beat.hz)
        hk_engine_dream_set_settings(engine.pointer, &settings)
    }
}

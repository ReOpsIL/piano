import AppKit
import DreamKit
import Foundation
import Observation

/// The hub of Horizon: the audio host, the engine and the dream, and the session chosen.
///
/// It is the listening app's counterpart of Hammerklavier's `EngineController`, much smaller: there
/// is no keyboard part to set up, only the dream, which plays on the engine's band parts. The dream
/// itself is `DreamModel`, the same one Hammerklavier's Dream page uses.
@MainActor
@Observable
final class HorizonModel {
    let dream = DreamModel()
    private(set) var session: Session
    /// What went wrong starting audio, if anything.
    private(set) var problem: String?

    @ObservationIgnored private var audioHost: AudioHost?
    @ObservationIgnored private var engine: EngineHandle?
    @ObservationIgnored private var pollTask: Task<Void, Never>?
    @ObservationIgnored private var started = false

    private static let sessionKey = "session"

    init() {
        let launchSession = HorizonLaunchOptions.session
        session = launchSession
            ?? UserDefaults.standard.string(forKey: Self.sessionKey).flatMap(Session.init(rawValue:)) ?? .focus
        dream.exportFolder = FileManager.default.homeDirectoryForCurrentUser
            .appendingPathComponent("Music").appendingPathComponent("Horizon")
        // A mood chosen from the traditions need not be one the session offers, and it stays chosen
        // across a relaunch. The session picks the mood only the first time, or when a launch
        // option names the session.
        if !dream.isRestored || launchSession != nil,
           !moods(for: session).contains(where: { $0.index == dream.saved.mood }) {
            applySession(session)
        }
        if let name = HorizonLaunchOptions.mood, let mood = dream.moods.first(where: { $0.name == name }) {
            dream.choose(mood: mood.index)
        }
        if let name = HorizonLaunchOptions.scale, let scale = dream.scales.first(where: { $0.name == name }) {
            dream.setScale(scale.index)
        }
    }

    // MARK: Session

    /// The moods a session offers, in its order.
    func moods(for session: Session) -> [DreamModel.Mood] {
        session.moodNames.compactMap { name in dream.moods.first { $0.name == name } }
    }

    /// Chooses a session: its first mood unless the one playing suits it too, its length and density.
    /// Choosing the session already chosen puts its length and density back.
    func choose(_ session: Session) {
        self.session = session
        UserDefaults.standard.set(session.rawValue, forKey: Self.sessionKey)
        applySession(session)
    }

    private func applySession(_ session: Session) {
        let offered = moods(for: session)
        if !offered.contains(where: { $0.index == dream.saved.mood }), let first = offered.first {
            dream.choose(mood: first.index)
        }
        dream.setMinutes(session.timers.first ?? 0)
        dream.setDensity(session.density)
    }

    // MARK: Audio

    /// Starts audio and the poll that reads the dream's state. Idempotent.
    func start() {
        guard !started else { return }
        started = true
        let host = AudioHost { [weak self] sampleRate in self?.engine(for: sampleRate) }
        host.isMuted = HorizonLaunchOptions.isMuted
        host.onErrorChange = { [weak self] error in self?.problem = error }
        audioHost = host
        host.start()
        pollTask = Task { @MainActor [weak self] in
            while !Task.isCancelled {
                guard let self else { return }
                self.poll()
                try? await Task.sleep(for: .milliseconds(33))
            }
        }
    }

    /// Stops the dream and the audio before quitting, so the audio thread never sees a dead engine.
    func shutDown() {
        pollTask?.cancel()
        dream.stop()
        audioHost?.stop()
    }

    /// An engine at this rate: the current one if the rate matches, else a new one, which the
    /// dream attaches to at the next poll (it sends its settings again then).
    private func engine(for sampleRate: Double) -> EngineHandle? {
        if let engine, engine.sampleRate == sampleRate { return engine }
        engine = EngineHandle(sampleRate: sampleRate, maxBlockFrames: AudioHost.maxBlockFrames)
        return engine
    }

    /// Plays through `engine` without starting audio: for the controls tests, which render it
    /// themselves. Then `poll()` reads the dream's state, as the poll does every frame.
    func use(_ engine: EngineHandle) {
        self.engine = engine
        poll()
    }

    func poll() {
        guard let engine else { return }
        if dream.attach(engine), HorizonLaunchOptions.startsPlaying, !dream.isPlaying { dream.togglePlay() }
        dream.update(from: engine)
    }

    /// Copies the most recent output (mono, oldest first) into `buffer`, for the Flow view.
    @discardableResult
    func readScope(into buffer: inout [Float]) -> Int {
        guard let engine else { return 0 }
        return buffer.withUnsafeMutableBufferPointer { pointer in
            guard let base = pointer.baseAddress else { return 0 }
            return engine.readScope(into: base, count: pointer.count)
        }
    }

    // MARK: Reading

    /// "32:14": what is left on the timer, or how long it has played when it goes on.
    var clock: String {
        let seconds = dream.remainingSeconds ?? dream.seconds
        return String(format: "%d:%02d", seconds / 60, seconds % 60)
    }

    /// Under the clock.
    var clockCaption: String {
        if !dream.isPlaying { return dream.saved.minutes == 0 ? "goes on until you stop it" : "a \(dream.saved.minutes)-minute \(session.title.lowercased()) session" }
        if dream.isEnding { return "fading out" }
        return dream.remainingSeconds == nil ? "playing" : "left of \(dream.saved.minutes) minutes"
    }
}

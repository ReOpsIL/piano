import Foundation
import Observation

/// Practice tools: the metronome, and slowing down or looping a part of a take as it plays back.
///
/// The metronome and the speed are kept between launches. The section belongs to the take loaded,
/// so a new take starts with the whole of it chosen and the loop off.
@MainActor
@Observable
final class PracticeModel {
    struct Saved: Codable, Equatable {
        var metronome = false
        var level: Float = 0.6
        var beatsPerBar = 4
        var speed: Float = 1

        init() {}

        init(from decoder: Decoder) throws {
            let c = try decoder.container(keyedBy: CodingKeys.self)
            metronome = try c.decodeIfPresent(Bool.self, forKey: .metronome) ?? false
            level = try c.decodeIfPresent(Float.self, forKey: .level) ?? 0.6
            beatsPerBar = try c.decodeIfPresent(Int.self, forKey: .beatsPerBar) ?? 4
            speed = try c.decodeIfPresent(Float.self, forKey: .speed) ?? 1
        }
    }

    /// Speeds to choose from: slowed down, for learning a passage, and as played.
    static let speeds: [Float] = [0.25, 0.5, 0.75, 1]
    static let barLengths = [2, 3, 4, 5, 6, 7]
    /// The shortest section that loops.
    static let shortestLoop = 0.5

    private(set) var saved = Saved() {
        didSet {
            if let data = try? JSONEncoder().encode(saved) { UserDefaults.standard.set(data, forKey: Self.savedKey) }
        }
    }

    private(set) var loopOn = false
    /// The section, in seconds of the take.
    private(set) var loopStart = 0.0
    private(set) var loopEnd = 0.0
    /// How long the take loaded is, in seconds.
    private(set) var takeLength = 0.0

    @ObservationIgnored private weak var engine: EngineHandle?
    private static let savedKey = "practiceSettings"

    init() {
        if let data = UserDefaults.standard.data(forKey: Self.savedKey),
           let loaded = try? JSONDecoder().decode(Saved.self, from: data) {
            saved = loaded
        }
    }

    /// True while anything here changes what is heard, so the transport can show it.
    var isActive: Bool { saved.metronome || saved.speed != 1 || loopOn }

    /// True when the section is narrower than the whole take, so its markers are worth showing.
    var hasSection: Bool { takeLength > 0 && (loopStart > 0.05 || loopEnd < takeLength - 0.05) }

    // MARK: Choices

    func toggleMetronome() {
        saved.metronome.toggle()
        applyMetronome()
    }

    func setLevel(_ level: Float) {
        saved.level = min(max(level, 0), 1)
        applyMetronome()
    }

    func setBeatsPerBar(_ beats: Int) {
        saved.beatsPerBar = min(max(beats, 1), 12)
        applyMetronome()
    }

    func setSpeed(_ speed: Float) {
        saved.speed = min(max(speed, 0.25), 2)
        engine?.setPlaybackSpeed(saved.speed)
    }

    func setLoop(_ on: Bool) {
        loopOn = on
        applyLoop()
    }

    /// Moves the section's ends, keeping it at least `shortestLoop` long and within the take.
    func setSection(start: Double, end: Double, length: Double) {
        let total = max(length, Self.shortestLoop)
        let a = min(max(start, 0), total - Self.shortestLoop)
        let b = min(max(end, a + Self.shortestLoop), total)
        if loopStart != a { loopStart = a }
        if loopEnd != b { loopEnd = b }
        applyLoop()
    }

    func toggleLoop() { setLoop(!loopOn) }

    /// The section starts at `seconds`. Past its end, the end goes back to the end of the take.
    func markStart(at seconds: Double) {
        let end = seconds >= loopEnd - Self.shortestLoop ? takeLength : loopEnd
        setSection(start: seconds, end: end, length: takeLength)
    }

    /// The section ends at `seconds`. Before its start, the start goes back to the start of the take.
    func markEnd(at seconds: Double) {
        let start = seconds <= loopStart + Self.shortestLoop ? 0 : loopStart
        setSection(start: start, end: seconds, length: takeLength)
    }

    /// The whole take again.
    func clearSection() {
        setSection(start: 0, end: takeLength, length: takeLength)
    }

    /// A new take: all of it, not looping.
    func takeLoaded(length: Double) {
        takeLength = length
        loopOn = false
        loopStart = 0
        loopEnd = length
        applyLoop()
    }

    // MARK: Engine

    /// Gives the model an engine, and sends it everything, because a new engine starts blank.
    @discardableResult
    func attach(_ engine: EngineHandle) -> Bool {
        guard self.engine !== engine else { return false }
        self.engine = engine
        applyMetronome()
        engine.setPlaybackSpeed(saved.speed)
        applyLoop()
        return true
    }

    private func applyMetronome() {
        engine?.setMetronome(saved.metronome, level: saved.level, beatsPerBar: saved.beatsPerBar)
    }

    private func applyLoop() {
        engine?.setPlaybackLoop(loopOn, from: loopStart, to: loopEnd)
    }
}

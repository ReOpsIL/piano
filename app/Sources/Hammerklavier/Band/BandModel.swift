import Foundation
import Observation
import PianoEngine

/// One way of playing, from the engine's table.
struct BandStyleEntry: Identifiable, Hashable, Sendable {
    let index: Int
    let name: String
    let family: String
    let description: String
    let tempo: Float
    let swing: Float
    let beatsPerBar: Int
    let hasBass: Bool
    let guitarPreset: String
    let bassPreset: String
    let progression: String

    var id: Int { index }
}

/// One progression, from the engine's table.
struct BandProgressionEntry: Identifiable, Hashable, Sendable {
    let index: Int
    let name: String
    let family: String
    let chart: String

    var id: Int { index }
}

/// The backing band as the UI sees it: what it is set to, and where it has got to.
///
/// The player chooses a style and a progression and presses Play. Choosing a style also sets the
/// tempo, sounds and chart it is usually heard with, so one choice is enough to start.
@MainActor
@Observable
final class BandModel {
    /// What is remembered between launches.
    private struct Saved: Codable {
        var style = 0
        var progression: Int?
        var customChart = ""
        var key = 0
        var tempo: Float = 132
        var busy: Float = 0.5
        var feel: Float = 0.5
        var swing: Float = -1
        var follow = false
        var guitarSound = ""
        var bassSound = ""
        var guitarLevel: Float = -6
        var bassLevel: Float = 0
    }

    private static let savedKey = "backingBand"
    static let noteNames = ["C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]

    let styles: [BandStyleEntry]
    let progressions: [BandProgressionEntry]
    @ObservationIgnored private var isLoading = true

    private var saved: Saved {
        didSet {
            // Only what the player chose: defaults must stay free to change with the tables.
            if !isLoading, let data = try? JSONEncoder().encode(saved) {
                UserDefaults.standard.set(data, forKey: Self.savedKey)
            }
        }
    }

    private(set) var isPlaying = false
    private(set) var isEnding = false
    private(set) var bar = 0
    private(set) var beat = 0
    /// The chart as printed, one entry a bar.
    private(set) var bars: [String] = []
    /// Set when the last chart typed in could not be read.
    private(set) var chartProblem: String?

    /// True while the band's two parts are being built, the first time it plays.
    private(set) var isStarting = false

    @ObservationIgnored private weak var engine: EngineHandle?
    @ObservationIgnored private var presetIndex: (String) -> Int? = { _ in nil }
    /// A part costs a whole piano model, so the band's are built when it first plays, not at launch.
    @ObservationIgnored private var partsBuilt = false

    init() {
        styles = (0..<Int(hk_band_style_count())).compactMap { index in
            var info = hk_band_style_info()
            guard hk_band_get_style(Int32(index), &info) else { return nil }
            return BandStyleEntry(index: index, name: String(cString: info.name), family: String(cString: info.family),
                                  description: String(cString: info.description), tempo: info.tempo, swing: info.swing,
                                  beatsPerBar: Int(info.beats_per_bar), hasBass: info.has_bass,
                                  guitarPreset: String(cString: info.guitar_preset),
                                  bassPreset: String(cString: info.bass_preset),
                                  progression: String(cString: info.progression))
        }
        progressions = (0..<Int(hk_band_progression_count())).compactMap { index in
            var info = hk_band_progression_info()
            guard hk_band_get_progression(Int32(index), &info) else { return nil }
            return BandProgressionEntry(index: index, name: String(cString: info.name),
                                        family: String(cString: info.family), chart: String(cString: info.chart))
        }
        if let data = UserDefaults.standard.data(forKey: Self.savedKey),
           let restored = try? JSONDecoder().decode(Saved.self, from: data) {
            saved = restored
        } else {
            saved = Saved()
            if let first = styles.first {
                saved.tempo = first.tempo
                saved.guitarSound = first.guitarPreset
                saved.bassSound = first.bassPreset
                saved.progression = progressions.first { $0.name == first.progression }?.index
            }
        }
        isLoading = false
    }

    // MARK: Reading

    var style: BandStyleEntry { styles[min(saved.style, styles.count - 1)] }
    var progression: BandProgressionEntry? { saved.progression.flatMap { $0 < progressions.count ? progressions[$0] : nil } }
    var key: Int { saved.key }
    var tempo: Float { saved.tempo }
    var busy: Float { saved.busy }
    var feel: Float { saved.feel }
    var followsLeftHand: Bool { saved.follow }
    var guitarSound: String { saved.guitarSound }
    var bassSound: String { saved.bassSound }
    var guitarLevel: Float { saved.guitarLevel }
    var bassLevel: Float { saved.bassLevel }
    /// The off-beat in use, 0.5 (straight) to 0.75.
    var swing: Float { saved.swing >= 0 ? saved.swing : style.swing }
    var customChart: String { saved.customChart }

    /// The note the chart sounds at home on, in the chosen key.
    func keyLabel(_ key: Int) -> String {
        let chart = progression?.chart ?? saved.customChart
        return Self.noteNames[(Self.firstRoot(of: chart) + key) % 12]
    }

    private static func firstRoot(of chart: String) -> Int {
        let naturals: [Character: Int] = ["C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11]
        guard let letter = chart.first(where: \.isLetter), let natural = naturals[letter] else { return 0 }
        let rest = chart.drop { $0 != letter }.dropFirst().first
        return (natural + (rest == "#" ? 1 : rest == "b" ? 11 : 0)) % 12
    }

    // MARK: Choosing

    /// Chooses a style, with the tempo, sounds and chart it is usually heard with.
    func choose(style index: Int) {
        guard styles.indices.contains(index) else { return }
        let chosen = styles[index]
        saved.style = index
        saved.swing = -1
        saved.tempo = chosen.tempo
        saved.guitarSound = chosen.guitarPreset
        saved.bassSound = chosen.bassPreset
        applySounds()
        if let match = progressions.first(where: { $0.name == chosen.progression }) {
            saved.progression = match.index
            applyChart()
        }
        applySettings()
    }

    func choose(progression index: Int) {
        guard progressions.indices.contains(index) else { return }
        saved.progression = index
        applyChart()
    }

    func choose(key: Int) {
        saved.key = ((key % 12) + 12) % 12
        applyChart()
    }

    /// Takes a chart typed in. It stays as it was if a chord cannot be read.
    func setCustomChart(_ text: String) {
        guard let engine else { return }
        guard hk_engine_band_set_chart(engine.pointer, text, 0) else {
            chartProblem = "A chord in that chart could not be read."
            return
        }
        chartProblem = nil
        saved.customChart = text
        saved.progression = nil
        saved.key = 0
        readChart()
    }

    func setCustomChartProblemCleared() { chartProblem = nil }

    func setTempo(_ value: Float) { saved.tempo = min(max(value.rounded(), 40), 300); applySettings() }
    func setBusy(_ value: Float) { saved.busy = min(max(value, 0), 1); applySettings() }
    func setFeel(_ value: Float) { saved.feel = min(max(value, 0), 1); applySettings() }
    func setSwing(_ value: Float) { saved.swing = min(max(value, 0.5), 0.75); applySettings() }
    func resetSwing() { saved.swing = -1; applySettings() }
    func setFollowsLeftHand(_ value: Bool) { saved.follow = value; applySettings() }

    func setGuitarSound(_ name: String) { saved.guitarSound = name; applySounds() }
    func setBassSound(_ name: String) { saved.bassSound = name; applySounds() }
    func setGuitarLevel(_ value: Float) { saved.guitarLevel = value; applyLevels() }
    func setBassLevel(_ value: Float) { saved.bassLevel = value; applyLevels() }

    // MARK: Playing

    /// Starts, or heads for the last chord if it is already playing.
    func togglePlay() {
        guard let engine else { return }
        guard !isStarting else { return }
        if isPlaying {
            if isEnding { stop() } else { hk_engine_band_end(engine.pointer) }
            return
        }
        applySettings()
        if partsBuilt {
            hk_engine_band_play(engine.pointer)
            return
        }
        // The first time: built away from the main thread, so the window does not stall.
        isStarting = true
        let guitar = presetIndex(saved.guitarSound).map { Int32($0) } ?? -1
        let bass = presetIndex(saved.bassSound).map { Int32($0) } ?? -1
        let levels = (saved.guitarLevel, saved.bassLevel)
        Task.detached { [weak self] in
            hk_engine_apply_part_preset(engine.pointer, HK_PART_BAND_GUITAR, guitar)
            hk_engine_apply_part_preset(engine.pointer, HK_PART_BAND_BASS, bass)
            Self.setLevel(levels.0, of: HK_PART_BAND_GUITAR, on: engine)
            Self.setLevel(levels.1, of: HK_PART_BAND_BASS, on: engine)
            hk_engine_band_play(engine.pointer)
            await self?.finishedStarting()
        }
    }

    private func finishedStarting() {
        partsBuilt = true
        isStarting = false
        // Anything chosen while they were being built.
        applySounds()
    }

    func stop() {
        guard let engine else { return }
        hk_engine_band_stop(engine.pointer)
    }

    // MARK: Engine

    /// Gives the model an engine. Everything is sent again, because a new engine starts blank.
    @discardableResult
    func attach(_ engine: EngineHandle, presetIndex: @escaping (String) -> Int?) -> Bool {
        guard self.engine !== engine else { return false }
        self.engine = engine
        self.presetIndex = presetIndex
        partsBuilt = false
        applyChart()
        applySettings()
        return true
    }

    func update(from engine: EngineHandle) {
        var status = hk_band_status()
        hk_engine_band_get_status(engine.pointer, &status)
        if isPlaying != status.playing { isPlaying = status.playing }
        if isEnding != status.ending { isEnding = status.ending }
        if bar != Int(status.bar) { bar = Int(status.bar) }
        if beat != Int(status.beat) { beat = Int(status.beat) }
    }

    private func applyChart() {
        guard let engine else { return }
        let text = progression?.chart ?? saved.customChart
        guard !text.isEmpty else { return }
        hk_engine_band_set_chart(engine.pointer, text, Int32(saved.key))
        chartProblem = nil
        readChart()
    }

    private func readChart() {
        guard let engine else { return }
        var buffer = [CChar](repeating: 0, count: 8192)
        hk_engine_band_get_chart(engine.pointer, &buffer, Int32(buffer.count))
        bars = String(cString: buffer).components(separatedBy: " | ")
    }

    private func applySettings() {
        guard let engine else { return }
        var settings = hk_band_settings(style: Int32(saved.style), tempo: saved.tempo, swing: saved.swing,
                                        busy: saved.busy, feel: saved.feel, follow_left_hand: saved.follow,
                                        split_midi: 59)
        hk_engine_band_set_settings(engine.pointer, &settings)
    }

    private func applySounds() {
        guard let engine, partsBuilt else { return }
        if let index = presetIndex(saved.guitarSound) {
            hk_engine_apply_part_preset(engine.pointer, HK_PART_BAND_GUITAR, Int32(index))
        }
        if let index = presetIndex(saved.bassSound) {
            hk_engine_apply_part_preset(engine.pointer, HK_PART_BAND_BASS, Int32(index))
        }
        applyLevels()
    }

    private func applyLevels() {
        guard let engine, partsBuilt else { return }
        Self.setLevel(saved.guitarLevel, of: HK_PART_BAND_GUITAR, on: engine)
        Self.setLevel(saved.bassLevel, of: HK_PART_BAND_BASS, on: engine)
    }

    private nonisolated static func setLevel(_ level: Float, of part: hk_part, on engine: EngineHandle) {
        var settings = hk_part_settings()
        hk_engine_get_part(engine.pointer, part, &settings)
        settings.level_db = level
        hk_engine_set_part(engine.pointer, part, &settings)
    }
}

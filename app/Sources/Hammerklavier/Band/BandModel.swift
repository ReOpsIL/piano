import AppKit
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
    let hasDrums: Bool
    let hasKeys: Bool
    let guitarPreset: String
    let bassPreset: String
    let drumPreset: String
    let keysPreset: String
    let progression: String

    var id: Int { index }
}

/// One chart: from the engine's table, or written or imported by the player.
struct BandChartItem: Identifiable, Hashable, Sendable, Codable {
    var name: String
    var family: String
    var chart: String
    var style: String?

    var id: String { family + "/" + name }
    var isUser: Bool { family == BandChartItem.userFamily }

    static let userFamily = "My Charts"
}

/// A chord of the chart, to look at before Play.
struct BandChartChord: Equatable, Sendable {
    let bar: Int
    let name: String
    let root: Int
    /// Its notes, and the scale that fits it, a bit per pitch class from C.
    let chordNotes: UInt32
    let scaleNotes: UInt32
    /// The keys the comping lesson plays it on, lowest first; empty with no lesson.
    let voicing: [Int]

    init(_ chord: hk_chart_chord) {
        bar = Int(chord.bar)
        name = withUnsafeBytes(of: chord.name) { bytes in
            String(decoding: bytes.bindMemory(to: UInt8.self).prefix { $0 != 0 }, as: UTF8.self)
        }
        root = Int(chord.root)
        chordNotes = chord.chord_notes
        scaleNotes = chord.scale_notes
        voicing = withUnsafeBytes(of: chord.notes) {
            Array($0.bindMemory(to: Int32.self).prefix(Int(max(chord.count, 0)))).map(Int.init)
        }
    }
}

/// Keys by name, for reading a voicing: middle C is C4.
enum BandChartNotes {
    static func names(_ notes: [Int]) -> String {
        let names = ["C", "C♯", "D", "E♭", "E", "F", "F♯", "G", "A♭", "A", "B♭", "B"]
        return notes.map { names[$0 % 12] + String($0 / 12 - 1) }.joined(separator: " ")
    }
}

/// The four players of the band, in the engine's order.
enum BandPlayer: Int, CaseIterable, Identifiable, Sendable {
    case guitar, bass, drums, keys

    var id: Int { rawValue }

    var title: String {
        switch self {
        case .guitar: "Guitar"
        case .bass: "Bass"
        case .drums: "Drums"
        case .keys: "Piano"
        }
    }

    var part: hk_part {
        switch self {
        case .guitar: HK_PART_BAND_GUITAR
        case .bass: HK_PART_BAND_BASS
        case .drums: HK_PART_BAND_DRUMS
        case .keys: HK_PART_BAND_KEYS
        }
    }
}

/// Moving through keys as the band goes round, so a form gets practised in all of them.
/// How much of the keyboard shows the band's chord and scale. Marks on every octave are a lot to
/// take in, so by default they sit in one octave from middle C, where a right hand plays.
enum BandMarkRange: Int, CaseIterable {
    case all, twoOctaves, oneOctave

    var title: String {
        switch self {
        case .all: "All octaves"
        case .twoOctaves: "Two octaves"
        case .oneOctave: "One octave"
        }
    }

    /// The MIDI notes that show marks.
    var notes: ClosedRange<Int> {
        switch self {
        case .all: 0...127
        case .twoOctaves: 60...83
        case .oneOctave: 60...71
        }
    }
}

enum BandKeyCycle: Int, CaseIterable, Identifiable, Sendable, Codable {
    case off, semitones, fourths

    var id: Int { rawValue }

    var title: String {
        switch self {
        case .off: "Stay"
        case .semitones: "Up a semitone"
        case .fourths: "Up a fourth"
        }
    }

    var step: Int { self == .semitones ? 1 : self == .fourths ? 5 : 0 }
}

/// The backing band as the UI sees it: what it is set to, and where it has got to.
///
/// The player chooses a style and a chart and presses Play. Choosing a style also sets the tempo,
/// sounds and chart it is usually heard with, so one choice is enough to start.
@MainActor
@Observable
final class BandModel {
    /// What is remembered between launches.
    private struct Saved: Codable {
        var style = 0
        var chartID: String?
        var customChart = ""
        var key = 0
        var tempo: Float = 132
        var busy: Float = 0.5
        var feel: Float = 0.5
        var swing: Float = -1
        var follow = false
        var sounds = ["", "", "", ""]
        var levels: [Float] = [-6, 0, -5, -3]
        var muted: UInt32 = 0
        var countIn = 0
        var choruses = 0
        var tempoClimb: Float = 0
        var keyCycle = BandKeyCycle.off
        /// dB the band is favoured over the keyboard parts, -30..30. Optional, so older saves still load.
        var balance: Float?
        /// Whether the keyboard shows the chord. Optional, so older saves still load.
        var chordOnKeys: Bool?
        /// Whether it also shows the scale that fits the chord.
        var scaleOnKeys: Bool?
        /// How much of the keyboard shows them, as a `BandMarkRange`.
        var markRange: Int?
        /// 1 to begin with the chart's last four bars. Optional, so older saves still load.
        var intro: Int?
        /// 1 to end with a tag, the last four bars twice more, before the last chord.
        var ending: Int?
    }

    private static let savedKey = "backingBand.v2"
    static let noteNames = ["C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]
    private static let userChartsFile = "BandCharts.json"

    let styles: [BandStyleEntry]
    let builtInCharts: [BandChartItem]
    /// The player's own. They stay on this Mac and are never part of the app.
    private(set) var userCharts: [BandChartItem] = []

    private var saved: Saved {
        didSet {
            // Only what the player chose: defaults must stay free to change with the tables.
            if !isLoading, let data = try? JSONEncoder().encode(saved) {
                UserDefaults.standard.set(data, forKey: Self.savedKey)
            }
        }
    }

    @ObservationIgnored private var isLoading = true

    private(set) var isPlaying = false
    private(set) var isEnding = false
    private(set) var isCountingIn = false
    private(set) var bar = 0
    private(set) var beat = 0
    private(set) var pass = 0
    /// The chord being played, a bit per pitch class from C; 0 with the band stopped.
    private(set) var chordNotes: UInt32 = 0
    /// Its root, 0 (C) to 11, or -1.
    private(set) var chordRoot = -1
    /// The scale that fits it, as pitch classes.
    private(set) var scaleNotes: UInt32 = 0
    /// The chart as printed, one entry a bar.
    private(set) var bars: [String] = []
    /// Set when the last chart typed in could not be read.
    private(set) var chartProblem: String?
    /// The bars going round, inclusive, or nil for the whole chart.
    private(set) var loop: ClosedRange<Int>?
    /// The chart's chords in order, each with the keys the lesson's voicing plays it on.
    private(set) var chartChords: [BandChartChord] = []
    /// The chord clicked on while the band is stopped, an index into `chartChords`, shown on the keys.
    private(set) var shownChord: Int?
    /// A word about the last import.
    private(set) var importMessage: String?

    /// True while the band's parts are being built, the first time it plays.
    private(set) var isStarting = false

    /// Learning to comp, over the band.
    let lesson = CompLessonModel()

    @ObservationIgnored private weak var engine: EngineHandle?
    @ObservationIgnored private var presetIndex: (String) -> Int? = { _ in nil }
    /// A part costs a whole piano model, so the band's are built when it first plays, not at launch.
    @ObservationIgnored private var partsBuilt = false
    @ObservationIgnored private var chartsURL: URL?
    @ObservationIgnored private var lastPass = 0
    @ObservationIgnored private var startTempo: Float?
    @ObservationIgnored private var startKey: Int?
    /// Called with the tempo whenever it changes. There is one tempo: the band's is also the
    /// patch's, so the arpeggiators and everything else in time follow it.
    @ObservationIgnored var onTempoChange: ((Float) -> Void)?

    init() {
        styles = (0..<Int(hk_band_style_count())).compactMap { index in
            var info = hk_band_style_info()
            guard hk_band_get_style(Int32(index), &info) else { return nil }
            return BandStyleEntry(index: index, name: String(cString: info.name), family: String(cString: info.family),
                                  description: String(cString: info.description), tempo: info.tempo, swing: info.swing,
                                  beatsPerBar: Int(info.beats_per_bar), hasBass: info.has_bass, hasDrums: info.has_drums,
                                  hasKeys: info.has_keys, guitarPreset: String(cString: info.guitar_preset),
                                  bassPreset: String(cString: info.bass_preset), drumPreset: String(cString: info.drum_preset),
                                  keysPreset: String(cString: info.keys_preset), progression: String(cString: info.progression))
        }
        builtInCharts = (0..<Int(hk_band_progression_count())).compactMap { index in
            var info = hk_band_progression_info()
            guard hk_band_get_progression(Int32(index), &info) else { return nil }
            return BandChartItem(name: String(cString: info.name), family: String(cString: info.family),
                                 chart: String(cString: info.chart), style: String(cString: info.style))
        }
        if let data = UserDefaults.standard.data(forKey: Self.savedKey),
           let restored = try? JSONDecoder().decode(Saved.self, from: data) {
            saved = restored
        } else {
            saved = Saved()
            if let first = styles.first {
                saved.tempo = first.tempo
                saved.sounds = [first.guitarPreset, first.bassPreset, first.drumPreset, first.keysPreset]
                saved.chartID = builtInCharts.first { $0.name == first.progression }?.id
            }
        }
        isLoading = false
        lesson.onChange = { [weak self] in
            self?.applySettings()
            self?.readChartChords()
        }
    }

    // MARK: Reading

    var style: BandStyleEntry { styles[min(saved.style, styles.count - 1)] }
    var charts: [BandChartItem] { builtInCharts + userCharts }
    var chart: BandChartItem? { saved.chartID.flatMap { id in charts.first { $0.id == id } } }
    var key: Int { saved.key }
    var tempo: Float { saved.tempo }
    var busy: Float { saved.busy }
    var feel: Float { saved.feel }
    var followsLeftHand: Bool { saved.follow }
    /// The off-beat in use, 0.5 (straight) to 0.75.
    var swing: Float { saved.swing >= 0 ? saved.swing : style.swing }
    var customChart: String { saved.customChart }
    var countIn: Int { saved.countIn }
    var choruses: Int { saved.choruses }
    var tempoClimb: Float { saved.tempoClimb }
    var keyCycle: BandKeyCycle { saved.keyCycle }

    func sound(of player: BandPlayer) -> String { saved.sounds[player.rawValue] }
    func level(of player: BandPlayer) -> Float { saved.levels[player.rawValue] }
    func isMuted(_ player: BandPlayer) -> Bool { saved.muted >> UInt32(player.rawValue) & 1 == 1 }

    /// False when the chosen style has no such player.
    func plays(_ player: BandPlayer) -> Bool {
        switch player {
        case .guitar: true
        case .bass: style.hasBass
        case .drums: style.hasDrums
        case .keys: style.hasKeys
        }
    }

    /// The note the chart sounds at home on, in the chosen key.
    func keyLabel(_ key: Int) -> String {
        Self.noteNames[(Self.firstRoot(of: chart?.chart ?? saved.customChart) + key) % 12]
    }

    private static func firstRoot(of chart: String) -> Int {
        let naturals: [Character: Int] = ["C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11]
        guard let letter = chart.first(where: \.isLetter), let natural = naturals[letter] else { return 0 }
        let rest = chart.drop { $0 != letter }.dropFirst().first
        return (natural + (rest == "#" ? 1 : rest == "b" ? 11 : 0)) % 12
    }

    // MARK: Choosing

    /// Chooses a style, with the tempo and sounds it is usually heard with.
    /// - Parameter withChart: also takes the chart it is usually heard with.
    func choose(style index: Int, withChart: Bool = true) {
        guard styles.indices.contains(index) else { return }
        let chosen = styles[index]
        saved.style = index
        saved.swing = -1
        saved.tempo = chosen.tempo
        saved.sounds = [chosen.guitarPreset, chosen.bassPreset, chosen.drumPreset, chosen.keysPreset]
        saved.levels[BandPlayer.guitar.rawValue] = chosen.family == "Rock & Pop" ? 0 : -6
        onTempoChange?(saved.tempo)
        applySounds()
        if withChart, let match = builtInCharts.first(where: { $0.name == chosen.progression }) {
            saved.chartID = match.id
            applyChart()
        }
        applySettings()
    }

    /// Chooses a chart. With nothing playing it also brings the style it sits best in.
    func choose(chart item: BandChartItem) {
        saved.chartID = item.id
        clearLoop()
        applyChart()
        if !isPlaying, let wanted = item.style, let match = styles.first(where: { $0.name == wanted }), match != style {
            choose(style: match.index, withChart: false)
        }
    }

    func choose(key: Int) {
        saved.key = ((key % 12) + 12) % 12
        applyChart(keepingShown: true)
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
        saved.chartID = nil
        saved.key = 0
        clearLoop()
        readChart()
    }

    func clearChartProblem() { chartProblem = nil }

    /// The settings as they stand (style, chart, key, tempo, sounds, levels…), to put back later:
    /// the assistant's Undo this turn. Playing or not is left alone.
    var settingsSnapshot: Data? { try? JSONEncoder().encode(saved) }

    /// The settings in a few words: "Medium Swing · Blues in F · F · 132".
    var settingsSummary: String {
        let chartName = chart?.name ?? "My chart"
        return "\(style.name) · \(chartName) · \(keyLabel(saved.key)) · \(Int(saved.tempo))"
    }

    /// Puts back settings taken with `settingsSnapshot`.
    func restoreSettings(_ snapshot: Data) {
        guard let restored = try? JSONDecoder().decode(Saved.self, from: snapshot) else { return }
        saved = restored
        clearLoop()
        applySounds()
        applyChart()
        applySettings()
        onTempoChange?(saved.tempo)
    }

    func setTempo(_ value: Float) {
        saved.tempo = min(max(value.rounded(), 40), 300)
        applySettings()
        onTempoChange?(saved.tempo)
    }
    func setBusy(_ value: Float) { saved.busy = min(max(value, 0), 1); applySettings() }
    func setFeel(_ value: Float) { saved.feel = min(max(value, 0), 1); applySettings() }
    func setSwing(_ value: Float) { saved.swing = min(max(value, 0.5), 0.75); applySettings() }
    func setFollowsLeftHand(_ value: Bool) { saved.follow = value; applySettings() }
    /// The chart's last four bars before the first, as a band brings a tune in.
    var playsIntro: Bool { saved.intro == 1 }
    /// A tag before the last chord: the last four bars twice more.
    var endsWithTag: Bool { saved.ending == 1 }
    func setPlaysIntro(_ value: Bool) { saved.intro = value ? 1 : 0; applySettings() }
    func setEndsWithTag(_ value: Bool) { saved.ending = value ? 1 : 0; applySettings() }

    func setCountIn(_ value: Int) { saved.countIn = min(max(value, 0), 4); applySettings() }
    func setChoruses(_ value: Int) { saved.choruses = min(max(value, 0), 64); applySettings() }
    func setTempoClimb(_ value: Float) { saved.tempoClimb = min(max(value.rounded(), 0), 20) }
    func setKeyCycle(_ value: BandKeyCycle) { saved.keyCycle = value }

    func setSound(_ name: String, of player: BandPlayer) {
        saved.sounds[player.rawValue] = name
        applySounds()
    }

    /// dB the band is favoured over the keyboard parts: above 0 the keys give way while the band
    /// plays, below 0 the band gives way. Patches are left as they are.
    var balance: Float { saved.balance ?? 0 }
    /// Shows the chord being played on the keyboard, root strongest.
    var chordOnKeys: Bool { saved.chordOnKeys ?? true }
    func setChordOnKeys(_ value: Bool) { saved.chordOnKeys = value }
    /// Also marks the notes of the scale that fits the chord.
    var scaleOnKeys: Bool { saved.scaleOnKeys ?? false }
    func setScaleOnKeys(_ value: Bool) { saved.scaleOnKeys = value }
    /// How much of the keyboard shows the chord and the scale.
    var markRange: BandMarkRange { saved.markRange.flatMap(BandMarkRange.init(rawValue:)) ?? .oneOctave }
    func setMarkRange(_ value: BandMarkRange) { saved.markRange = value.rawValue }
    func setBalance(_ value: Float) { saved.balance = min(max(value, -30), 30); applySettings() }

    func setLevel(_ value: Float, of player: BandPlayer) {
        saved.levels[player.rawValue] = value
        applyLevels()
    }

    func toggleMute(_ player: BandPlayer) {
        saved.muted ^= 1 << UInt32(player.rawValue)
        applySettings()
    }

    /// Shows a chord of the chart on the keys, to learn it before Play; the same chord again, or
    /// nil, hides it. It goes when the band starts.
    func show(chord index: Int?) {
        guard let index, chartChords.indices.contains(index), index != shownChord else {
            shownChord = nil
            return
        }
        shownChord = index
    }

    /// The chords of a bar of the chart, as indices into `chartChords`.
    func chords(inBar bar: Int) -> [Int] {
        chartChords.indices.filter { chartChords[$0].bar == bar }
    }

    /// The chord sounding as a bar begins, which a bar with no chord of its own holds.
    func chord(soundingAt bar: Int) -> Int? {
        chartChords.indices.last { chartChords[$0].bar <= bar }
    }

    /// The chord the band plays now as notes, root lowest, for the chord name and the fretboard;
    /// empty when stopped or counting in. The band plays on its own parts, so its chords never
    /// show as keys held.
    var playingChord: [Int] {
        guard isPlaying, !isCountingIn else { return [] }
        return DreamNotes.pitches(root: chordRoot, notes: chordNotes)
    }

    /// The name of the chord the band plays next, as the chart spells it, going round the marked
    /// bars or back to the top; nil when stopped, ending, or when the next chord is the same one.
    var nextChordName: String? {
        guard isPlaying, !isEnding, let current = currentChartChord else { return nil }
        var next = current + 1
        if let loop, next >= chartChords.count || chartChords[next].bar > loop.upperBound {
            next = chord(soundingAt: loop.lowerBound) ?? 0
        } else if next >= chartChords.count {
            next = 0
        }
        let name = chartChords[next].name
        return name == chartChords[current].name ? nil : name
    }

    /// The chord of the chart being played, an index into `chartChords`: the one in this bar with
    /// the notes sounding, or else the one the bar holds.
    private var currentChartChord: Int? {
        guard !chartChords.isEmpty else { return nil }
        let sounds = { (index: Int) in
            self.chartChords[index].root == self.chordRoot && self.chartChords[index].chordNotes == self.chordNotes
        }
        if let matching = chords(inBar: bar).last(where: sounds) { return matching }
        // The band works each step out a moment early, so just before a bar line it already plays
        // the next bar's first chord while the bar shown is still this one.
        let following = loop.map { bar >= $0.upperBound ? $0.lowerBound : bar + 1 }
            ?? (bar + 1 < bars.count ? bar + 1 : 0)
        if let ahead = chords(inBar: following).first ?? chord(soundingAt: following), sounds(ahead) { return ahead }
        return chord(soundingAt: bar)
    }

    /// A click on a bar: sets the start of a loop, then its end. Another click clears it.
    func tapBar(_ index: Int) {
        if let current = loop {
            if current.count == 1, index > current.lowerBound {
                loop = current.lowerBound...index
            } else {
                loop = nil
            }
        } else {
            loop = index...index
        }
        applySettings()
        readChartChords()
    }

    private func clearLoop() {
        guard loop != nil else { return }
        loop = nil
        applySettings()
        readChartChords()
    }

    // MARK: My Charts

    /// Keeps a chart in the player's own library, replacing one of the same name.
    func saveChart(named name: String, chart text: String) {
        let trimmed = name.trimmingCharacters(in: .whitespacesAndNewlines)
        guard !trimmed.isEmpty, let engine, hk_engine_band_set_chart(engine.pointer, text, Int32(saved.key)) else {
            chartProblem = "That needs a name, and chords that can be read."
            return
        }
        let item = BandChartItem(name: trimmed, family: BandChartItem.userFamily, chart: text, style: style.name)
        userCharts.removeAll { $0.name == trimmed }
        userCharts.append(item)
        userCharts.sort { $0.name.localizedCaseInsensitiveCompare($1.name) == .orderedAscending }
        writeUserCharts()
        chartProblem = nil
        saved.chartID = item.id
        saved.key = 0
        applyChart()
    }

    func delete(_ item: BandChartItem) {
        userCharts.removeAll { $0.id == item.id }
        writeUserCharts()
        if saved.chartID == item.id { saved.chartID = nil }
    }

    /// Reads charts from a text file: a title on one line, its chords below, and a blank line between.
    func importCharts(from url: URL) {
        guard let text = try? String(contentsOf: url, encoding: .utf8) else {
            importMessage = "That file could not be read."
            return
        }
        let parsed = BandChartText.parse(text)
        var added = 0, skipped = 0
        for entry in parsed {
            guard let engine, hk_engine_band_set_chart(engine.pointer, entry.chart, 0) else {
                skipped += 1
                continue
            }
            userCharts.removeAll { $0.name == entry.name }
            userCharts.append(BandChartItem(name: entry.name, family: BandChartItem.userFamily, chart: entry.chart, style: style.name))
            added += 1
        }
        userCharts.sort { $0.name.localizedCaseInsensitiveCompare($1.name) == .orderedAscending }
        writeUserCharts()
        applyChart()
        importMessage = skipped == 0 ? "Added \(added) charts." : "Added \(added), and left out \(skipped) that could not be read."
    }

    private func loadUserCharts() {
        guard let chartsURL, let data = try? Data(contentsOf: chartsURL),
              let items = try? JSONDecoder().decode([BandChartItem].self, from: data) else { return }
        userCharts = items
    }

    private func writeUserCharts() {
        guard let chartsURL, let data = try? JSONEncoder().encode(userCharts) else { return }
        try? data.write(to: chartsURL, options: .atomic)
    }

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
        lastPass = 0
        startTempo = saved.tempo
        startKey = saved.key
        if partsBuilt {
            hk_engine_band_play(engine.pointer)
            return
        }
        // The first time: built away from the main thread, so the window does not stall.
        isStarting = true
        let presets = BandPlayer.allCases.map { (player: $0, index: presetIndex(sound(of: $0)), level: level(of: $0)) }
            .map { (part: $0.player.part, index: Int32($0.index ?? -1), level: $0.level) }
        Task.detached { [weak self] in
            for preset in presets {
                hk_engine_apply_part_preset(engine.pointer, preset.part, preset.index)
                Self.setLevel(preset.level, of: preset.part, on: engine)
            }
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

    /// The dream took the band's parts: the next Play gives them the band's sounds again.
    func partsTaken() { partsBuilt = false }

    // MARK: Engine

    /// Gives the model an engine. Everything is sent again, because a new engine starts blank.
    @discardableResult
    func attach(_ engine: EngineHandle, directory: URL, presetIndex: @escaping (String) -> Int?) -> Bool {
        guard self.engine !== engine else { return false }
        self.engine = engine
        self.presetIndex = presetIndex
        chartsURL = directory.appendingPathComponent(Self.userChartsFile)
        loadUserCharts()
        partsBuilt = false
        applyChart()
        applySettings()
        return true
    }

    func update(from engine: EngineHandle) {
        var status = hk_band_status()
        hk_engine_band_get_status(engine.pointer, &status)
        if isPlaying != status.playing {
            isPlaying = status.playing
            if status.playing { shownChord = nil } else { finishedPlaying() }
        }
        if isEnding != status.ending { isEnding = status.ending }
        if isCountingIn != status.counting_in { isCountingIn = status.counting_in }
        if chordNotes != status.chord_notes { chordNotes = status.chord_notes }
        if chordRoot != Int(status.chord_root) { chordRoot = Int(status.chord_root) }
        if scaleNotes != status.scale_notes { scaleNotes = status.scale_notes }
        if bar != Int(status.bar) { bar = Int(status.bar) }
        if beat != Int(status.beat) { beat = Int(status.beat) }
        if pass != Int(status.pass) {
            pass = Int(status.pass)
            if pass > lastPass {
                lastPass = pass
                nextPass()
            }
        }
        lesson.update(from: engine, playing: status.playing)
    }

    /// Practice: each time round is a little faster, or in another key.
    private func nextPass() {
        if saved.tempoClimb > 0 { setTempo(saved.tempo + saved.tempoClimb) }
        if saved.keyCycle != .off { choose(key: saved.key + saved.keyCycle.step) }
    }

    /// Back to where practice started, so the next run does not begin at the top speed.
    private func finishedPlaying() {
        if saved.tempoClimb > 0, let startTempo { setTempo(startTempo) }
        if saved.keyCycle != .off, let startKey { choose(key: startKey) }
    }

    private func applyChart(keepingShown: Bool = false) {
        guard let engine else { return }
        let text = chart?.chart ?? saved.customChart
        guard !text.isEmpty else { return }
        hk_engine_band_set_chart(engine.pointer, text, Int32(saved.key))
        chartProblem = nil
        readChart(keepingShown: keepingShown)
    }

    /// Reads the chart back. A new key keeps the chord shown on the keys; a new chart does not.
    private func readChart(keepingShown: Bool = false) {
        guard let engine else { return }
        var buffer = [CChar](repeating: 0, count: 16384)
        hk_engine_band_get_chart(engine.pointer, &buffer, Int32(buffer.count))
        bars = String(cString: buffer).components(separatedBy: " | ")
        if !keepingShown { shownChord = nil }
        readChartChords()
    }

    /// The chart's chords, voiced as the lesson would first play them from where the band starts.
    private func readChartChords() {
        guard let engine else { return }
        let voicing = lesson.isOn ? Int32(lesson.voicing.rawValue) : 0
        let first = Int32(loop?.lowerBound ?? 0)
        let count = Int(hk_engine_band_get_chart_chords(engine.pointer, voicing, first, nil, 0))
        var buffer = [hk_chart_chord](repeating: hk_chart_chord(), count: count)
        let written = Int(hk_engine_band_get_chart_chords(engine.pointer, voicing, first, &buffer, Int32(count)))
        let chords = buffer.prefix(written).map(BandChartChord.init)
        if chords != chartChords { chartChords = chords }
        if let shown = shownChord, !chartChords.indices.contains(shown) { shownChord = nil }
    }

    private func applySettings() {
        guard let engine else { return }
        // In a lesson the comping is the piano's, or yours: the guitar steps out, and the left hand
        // plays rather than steering.
        var muted = saved.muted
        if lesson.isOn {
            let keys = UInt32(1) << UInt32(BandPlayer.keys.rawValue)
            muted |= UInt32(1) << UInt32(BandPlayer.guitar.rawValue)
            muted = lesson.yourTurn ? muted | keys : muted & ~keys
        }
        var settings = hk_band_settings(style: Int32(saved.style), tempo: saved.tempo, swing: saved.swing,
                                        busy: saved.busy, feel: saved.feel, follow_left_hand: saved.follow && !lesson.isOn,
                                        split_midi: 59, muted: muted,
                                        loop_first: Int32(loop?.lowerBound ?? -1), loop_last: Int32(loop?.upperBound ?? -1),
                                        count_in: Int32(saved.countIn), choruses: Int32(saved.choruses),
                                        comp_voicing: lesson.isOn ? Int32(lesson.voicing.rawValue) : 0,
                                        comp_rhythm: Int32(lesson.rhythm.rawValue),
                                        intro: Int32(saved.intro ?? 0), ending: Int32(saved.ending ?? 0),
                                        lead: Int32(HK_BAND_LEAD_OFF.rawValue), seed: 1)
        hk_engine_band_set_settings(engine.pointer, &settings)
        hk_engine_band_set_balance(engine.pointer, balance / 30)
    }

    private func applySounds() {
        guard let engine, partsBuilt else { return }
        for player in BandPlayer.allCases {
            if let index = presetIndex(sound(of: player)) {
                hk_engine_apply_part_preset(engine.pointer, player.part, Int32(index))
            }
        }
        applyLevels()
    }

    private func applyLevels() {
        guard let engine, partsBuilt else { return }
        for player in BandPlayer.allCases { Self.setLevel(level(of: player), of: player.part, on: engine) }
    }

    private nonisolated static func setLevel(_ level: Float, of part: hk_part, on engine: EngineHandle) {
        var settings = hk_part_settings()
        hk_engine_get_part(engine.pointer, part, &settings)
        settings.level_db = level
        hk_engine_set_part(engine.pointer, part, &settings)
    }
}

/// Reads the plain text format of chart files.
enum BandChartText {
    /// Blocks are split by a blank line. A block's first line is its title, and the rest its chords.
    static func parse(_ text: String) -> [(name: String, chart: String)] {
        var entries: [(name: String, chart: String)] = []
        var block: [String] = []
        func finish() {
            // Lines are joined with a bar line, so one a line already opens or closes with comes
            // off first. Left on, the two would make an empty bar at every line break, and the
            // engine reads an empty bar as the chord before it held for a bar more.
            let lines = block.dropFirst()
                .map { $0.trimmingCharacters(in: CharacterSet(charactersIn: "| \t")) }
                .filter { !$0.isEmpty }
            if !lines.isEmpty { entries.append((block[0], lines.joined(separator: " | "))) }
            block = []
        }
        for line in text.components(separatedBy: .newlines) {
            let trimmed = line.trimmingCharacters(in: .whitespaces)
            if trimmed.isEmpty { finish() } else { block.append(trimmed) }
        }
        finish()
        return entries
    }
}

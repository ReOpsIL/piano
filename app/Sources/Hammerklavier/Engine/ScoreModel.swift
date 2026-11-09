import Foundation
import Notation
import PianoEngine

/// The take opened, as a score above the keys.
///
/// A file can be shown when it has a beat to write it on: a tempo, and either a time signature (a
/// take played to the click has one) or notes that keep to the grid, as a file written in a
/// sequencer or notation program does. Anything else still plays; the strip says why it is blank.
@MainActor
@Observable
final class ScoreModel {
    enum State {
        case noTake
        case unreadable(String)
        case ready(Score, ScoreLayout)
    }

    private static let shownKey = "scoreShown"

    /// The switch: the strip is above the keys.
    private(set) var isShown = UserDefaults.standard.bool(forKey: ScoreModel.shownKey) {
        didSet { UserDefaults.standard.set(isShown, forKey: Self.shownKey) }
    }

    private(set) var state = State.noTake
    /// The name of the take shown.
    private(set) var name: String?

    func toggle() { isShown.toggle() }

    // MARK: Large print

    private static let scaleKey = "scoreScale"
    private static let contrastKey = "scoreHighContrast"

    /// The sizes the score can be drawn at, against the normal size: large print for a reader who
    /// needs it. The strip grows to fit, taking room from the page above it; the keys keep theirs.
    static let scales: [Double] = [1, 1.5, 2, 2.5, 3]

    /// How much larger than normal the score is drawn. Where the window is too short for it, the
    /// strip draws as large as fits.
    private(set) var scale: Double = ScoreModel.savedScale {
        didSet { UserDefaults.standard.set(scale, forKey: Self.scaleKey) }
    }

    /// Full-strength ink on a black ground, staff lines as dark as the notes, and every line and
    /// glyph drawn heavier: for a reader with low vision, at any size.
    private(set) var isHighContrast = DebugLaunchOptions.scoreHighContrast
        || UserDefaults.standard.bool(forKey: ScoreModel.contrastKey) {
        didSet { UserDefaults.standard.set(isHighContrast, forKey: Self.contrastKey) }
    }

    func setScale(_ value: Double) { scale = Self.nearestScale(to: value) }

    /// One size larger (`steps` > 0) or smaller, stopping at the ends.
    func stepScale(by steps: Int) {
        let index = Self.scales.firstIndex(of: scale) ?? 0
        scale = Self.scales[min(max(index + steps, 0), Self.scales.count - 1)]
    }

    func toggleHighContrast() { isHighContrast.toggle() }

    var canEnlarge: Bool { scale < Self.scales[Self.scales.count - 1] }
    var canReduce: Bool { scale > Self.scales[0] }

    /// A size as it is shown in the menus.
    static func title(of scale: Double) -> String { scale == 1 ? "Normal Size" : "\(Int((scale * 100).rounded())) %" }

    static func nearestScale(to value: Double) -> Double {
        scales.min { abs($0 - value) < abs($1 - value) } ?? 1
    }

    private static var savedScale: Double {
        if let debug = DebugLaunchOptions.scoreScale { return nearestScale(to: debug) }
        let saved = UserDefaults.standard.double(forKey: scaleKey)
        return saved > 0 ? nearestScale(to: saved) : 1
    }

    /// Reads a take just opened or recorded.
    func load(_ data: Data, name: String) {
        self.name = name
        guard let file = EngineHandle.score(of: data) else {
            state = .unreadable("This is not a MIDI file.")
            return
        }
        let info = file.info
        let tempos = withUnsafeBytes(of: info.tempos) { raw in
            Array(raw.bindMemory(to: hk_score_tempo.self).prefix(Int(info.tempo_count)))
                .map { ScoreInput.Tempo(beat: $0.beat, seconds: $0.seconds, bpm: $0.bpm) }
        }
        let input = ScoreInput(
            notes: file.notes.map { ScoreInput.Note(beat: $0.beat, length: $0.length, midi: Int($0.midi), track: Int($0.track)) },
            tempos: tempos,
            hasTempo: info.has_tempo,
            meter: info.has_meter ? (Int(info.numerator), Int(info.denominator)) : nil,
            key: info.has_key ? (Int(info.fifths), info.minor) : nil)
        if let problem = Transcriber.problem(with: input) {
            state = .unreadable(problem.message)
        } else if let score = Transcriber.score(of: input) {
            state = .ready(score, ScoreLayout(score: score))
        } else {
            state = .unreadable(ScoreProblem.noNotes.message)
        }
    }

    /// Why the take cannot be shown, if it cannot.
    var problem: String? {
        if case .unreadable(let message) = state { return message }
        return nil
    }
}

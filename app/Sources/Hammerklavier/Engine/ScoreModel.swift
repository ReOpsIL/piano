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

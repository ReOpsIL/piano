@testable import Notation
import XCTest

final class TranscriberTests: XCTestCase {
    private typealias Note = ScoreInput.Note

    private func notes(_ list: [(Double, Double, Int)], track: Int = 0) -> [Note] {
        list.map { Note(beat: $0.0, length: $0.1, midi: $0.2, track: track) }
    }

    // MARK: A beat to write on

    func testAFileWithNoTempoIsRefused() {
        let input = ScoreInput(notes: notes([(0, 1, 60)]), hasTempo: false)
        XCTAssertEqual(Transcriber.problem(with: input), .noTempo)
        XCTAssertNil(Transcriber.score(of: input))
    }

    func testAFreeTakeIsRefusedButOneOnTheGridIsNot() {
        // Played freely: onsets anywhere, no time signature.
        let free = (0..<40).map { Note(beat: Double($0) * 0.437 + 0.11, length: 0.3, midi: 60 + $0 % 12) }
        XCTAssertEqual(Transcriber.problem(with: ScoreInput(notes: free, meter: nil)), .playedFreely)
        // With a time signature (a take played to the click) the beat is trusted, and the notes snapped.
        XCTAssertNil(Transcriber.problem(with: ScoreInput(notes: free, meter: (4, 4))))
        // On the grid, a time signature is not needed.
        let written = notes([(0, 1, 60), (1, 0.5, 62), (1.5, 0.25, 64), (1.75, 0.25, 65), (2, 2, 67)])
        XCTAssertNil(Transcriber.problem(with: ScoreInput(notes: written, meter: nil)))
        XCTAssertEqual(Transcriber.problem(with: ScoreInput(notes: [])), .noNotes)
    }

    // MARK: Note values

    private func values(_ events: [ScoreEvent]) -> [String] {
        events.map { event in
            let name: String
            switch event.value {
            case .whole: name = "w"
            case .half: name = "h"
            case .quarter: name = "q"
            case .eighth: name = "e"
            case .sixteenth: name = "s"
            }
            return (event.isRest ? "r" : "") + name + String(repeating: ".", count: event.dots)
                + (event.triplet ? "3" : "") + (event.notes.contains { $0.tiedToNext } ? "~" : "")
        }
    }

    private func firstVoice(_ list: [(Double, Double, Int)], meter: (Int, Int) = (4, 4),
                            key: (fifths: Int, minor: Bool)? = nil) -> [ScoreEvent] {
        let score = Transcriber.score(of: ScoreInput(notes: notes(list), meter: meter, key: key))
        return score?.staves[0].voices[0] ?? []
    }

    func testValuesAndRestsInABar() {
        // Quarter, two eighths, a dotted quarter and an eighth rest.
        let events = firstVoice([(0, 1, 72), (1, 0.5, 72), (1.5, 0.5, 72), (2, 1.5, 72)])
        XCTAssertEqual(values(events), ["q", "e", "e", "q.", "re"])
    }

    func testANoteAcrossTheBarIsTied() {
        let events = firstVoice([(3, 2, 72)])
        // After a quarter on two, a quarter rest and a half: rests show the middle of the bar.
        XCTAssertEqual(values(events), ["rh.", "q~", "q", "rq", "rh"])
        XCTAssertTrue(events[2].notes[0].tiedFromPrevious)
    }

    func testAnOffbeatNoteIsTiedAcrossTheBeat() {
        // The and of one to the and of two: an eighth tied to an eighth... then a quarter's room.
        let events = firstVoice([(0.5, 1, 72)])
        XCTAssertEqual(values(events), ["re", "e~", "e", "re", "rh"])
    }

    func testSixteenthsAndTriplets() {
        let events = firstVoice([(0, 0.25, 72), (0.25, 0.25, 74), (0.5, 0.5, 76),
                                 (1, 1.0 / 3, 72), (1 + 1.0 / 3, 1.0 / 3, 74), (1 + 2.0 / 3, 1.0 / 3, 76), (2, 2, 77)])
        XCTAssertEqual(values(events), ["s", "s", "e", "e3", "e3", "e3", "h"])
    }

    func testAWholeBarRestAndThreeFour() {
        let events = firstVoice([(3, 3, 72)], meter: (3, 4))
        XCTAssertEqual(values(events), ["rw", "h."])
        XCTAssertTrue(events[0].wholeBar)
    }

    func testSixEightGroupsInDottedQuarters() {
        let events = firstVoice([(0, 1.5, 72), (1.5, 0.5, 72), (2, 0.5, 72), (2.5, 0.5, 72)], meter: (6, 8))
        XCTAssertEqual(values(events), ["q.", "e", "e", "e"])
    }

    // MARK: Staves, voices and spelling

    func testStavesFollowTheTracks() {
        // A melody that dips below middle C stays in the treble; a bass line in the bass.
        let melody = notes([(0, 1, 72), (1, 1, 59), (2, 2, 67)], track: 0)
        let bass = notes([(0, 4, 45)], track: 2)
        let score = Transcriber.score(of: ScoreInput(notes: melody + bass))
        XCTAssertEqual(score?.staves[0].voices[0].filter { !$0.isRest }.count, 3)
        XCTAssertEqual(score?.staves[1].voices[0].first?.notes.first?.midi, 45)
    }

    func testTwoVoicesWhenNotesOverlap() {
        // A held half note under moving quarters.
        let input = notes([(0, 1, 76), (1, 1, 77), (0, 2, 67)])
        let score = Transcriber.score(of: ScoreInput(notes: input))
        XCTAssertEqual(score?.staves[0].voices.count, 2)
        XCTAssertEqual(score?.staves[0].voices[0].first?.notes.map(\.midi), [76])
        XCTAssertEqual(score?.staves[0].voices[1].first?.notes.map(\.midi), [67])
    }

    func testTheHigherVoiceIsTheUpperOneWhicheverCameFirst() {
        // A held C, and an E entering a sixteenth later above it (Bach's left hand in the Prelude).
        let input = notes([(0, 2, 48), (0.25, 1.75, 52), (2, 2, 48), (2.25, 1.75, 52)])
        let score = Transcriber.score(of: ScoreInput(notes: input, key: (0, false)))
        let voices = score?.staves[1].voices ?? []
        XCTAssertEqual(voices.count, 2)
        XCTAssertEqual(voices.first?.first { !$0.isRest }?.notes.map(\.midi), [52])
        XCTAssertEqual(voices.last?.first { !$0.isRest }?.notes.map(\.midi), [48])
    }

    func testSpellingFollowsTheKey() {
        let flats = Transcriber.Speller(fifths: -3, minor: false)  // E♭ major
        XCTAssertEqual(flats.spell(3).letter, 2)   // E♭
        XCTAssertEqual(flats.spell(3).alter, -1)
        XCTAssertEqual(flats.spell(6).alter, -1)   // G♭, not F♯
        let aMinor = Transcriber.Speller(fifths: 0, minor: true)
        XCTAssertEqual(aMinor.spell(8).letter, 4)  // G♯, the leading note
        XCTAssertEqual(aMinor.spell(8).alter, 1)
        XCTAssertEqual(aMinor.spell(10).alter, -1) // B♭
        let dMinor = Transcriber.Speller(fifths: -1, minor: true)
        XCTAssertEqual(dMinor.spell(1).letter, 0)  // C♯ in D minor
        XCTAssertEqual(dMinor.spell(1).alter, 1)
        XCTAssertEqual(Transcriber.Speller(fifths: 0, minor: false).note(60).step, 28)
    }

    func testAccidentalsLastTheBar() {
        let events = firstVoice([(0, 1, 73), (1, 1, 73), (2, 1, 72), (4, 1, 73)], key: (0, false))
        let printed = events.filter { !$0.isRest }.map { $0.notes[0].accidental }
        XCTAssertEqual(printed, [1, nil, 0, 1])
    }

    func testTheKeyIsFoundFromTheNotes() {
        let eFlat = notes([(0, 2, 63), (2, 1, 67), (3, 1, 70), (4, 2, 68), (6, 1, 65), (7, 1, 62), (8, 4, 63), (12, 2, 58)])
        XCTAssertEqual(Transcriber.estimateKey(eFlat).fifths, -3)
        let aMinor = notes([(0, 2, 57), (2, 1, 60), (3, 1, 64), (4, 2, 69), (6, 1, 68), (7, 1, 71), (8, 4, 69), (12, 2, 64)])
        let key = Transcriber.estimateKey(aMinor)
        XCTAssertEqual(key.fifths, 0)
        XCTAssertTrue(key.minor)
    }

    // MARK: Chords

    func testChordsComeFromTheAccompaniment() {
        let melody = notes([(0, 1, 76), (1, 1, 74), (2, 1, 72), (3, 1, 71), (4, 4, 72)], track: 0)
        let piano = notes([(0, 4, 57), (0, 4, 60), (0, 4, 64), (4, 4, 55), (4, 4, 59), (4, 4, 62), (4, 4, 65)], track: 1)
        let score = Transcriber.score(of: ScoreInput(notes: melody + piano))
        XCTAssertEqual(score?.chords.map(\.name), ["Am", "G7"])
        XCTAssertEqual(score?.chords.map(\.start), [0, 48])
    }

    func testAnArpeggioDoesNotChangeTheChord() {
        let arpeggio = notes([(0, 2, 48), (0, 2, 52), (0, 2, 55), (2, 0.5, 60), (2.5, 0.5, 64), (3, 0.5, 67)])
        let score = Transcriber.score(of: ScoreInput(notes: arpeggio))
        XCTAssertEqual(score?.chords.map(\.name), ["C"])
    }

    // MARK: Time and layout

    func testSecondsAndUnitsFollowTheTempoMap() throws {
        let tempos = [ScoreInput.Tempo(beat: 0, seconds: 0, bpm: 120), ScoreInput.Tempo(beat: 4, seconds: 2, bpm: 60)]
        let score = try XCTUnwrap(Transcriber.score(of: ScoreInput(notes: notes([(0, 8, 60)]), tempos: tempos)))
        XCTAssertEqual(score.units(atSeconds: 1), 24, accuracy: 1e-9)
        XCTAssertEqual(score.units(atSeconds: 3), 60, accuracy: 1e-9)
        XCTAssertEqual(score.seconds(atUnits: 60), 3, accuracy: 1e-9)
    }

    func testTheLayoutMovesOnWithTheMusic() throws {
        let score = try XCTUnwrap(Transcriber.score(of: ScoreInput(notes: notes([(0, 1, 60), (1, 1, 62), (2, 2, 64), (4, 4, 65)]))))
        let layout = ScoreLayout(score: score)
        XCTAssertGreaterThan(layout.width, layout.headerWidth)
        var last = -1.0
        for units in stride(from: 0.0, through: Double(score.totalUnits), by: 3) {
            let x = layout.x(atUnits: units)
            XCTAssertGreaterThanOrEqual(x, last)
            last = x
        }
        XCTAssertFalse(layout.glyphs.isEmpty)
        // And back: the moment at an x is the one placed there.
        for units in [0.0, 12, 24, 30, 48, 72] {
            XCTAssertEqual(layout.units(atX: layout.x(atUnits: units)), units, accuracy: 1e-6)
        }
        XCTAssertEqual(layout.staffTops.count, 2)
    }
}

final class SpellingByChordTests: XCTestCase {
    func testANoteOutsideTheKeyIsSpelledByItsChord() throws {
        // In C (the notes say so), over A minor-major seven: G sharp, not A flat.
        let notes = [ScoreInput.Note(beat: 0, length: 4, midi: 57, track: 1), ScoreInput.Note(beat: 0, length: 4, midi: 60, track: 1),
                     ScoreInput.Note(beat: 0, length: 4, midi: 64, track: 1), ScoreInput.Note(beat: 0, length: 4, midi: 68, track: 1),
                     ScoreInput.Note(beat: 4, length: 4, midi: 54, track: 1), ScoreInput.Note(beat: 4, length: 4, midi: 57, track: 1),
                     ScoreInput.Note(beat: 4, length: 4, midi: 60, track: 1), ScoreInput.Note(beat: 4, length: 4, midi: 63, track: 1)]
        let score = try XCTUnwrap(Transcriber.score(of: ScoreInput(notes: notes, key: (0, false))))
        XCTAssertEqual(score.chords.map(\.name), ["Am(maj7)", "F♯dim7"])
        let treble = score.staves[0].voices[0].filter { !$0.isRest }
        let gSharp = try XCTUnwrap(treble.first?.notes.first { $0.midi == 68 })
        XCTAssertEqual(gSharp.step % 7, 4)  // G
        XCTAssertEqual(gSharp.alter, 1)
        let eFlat = try XCTUnwrap(treble.last?.notes.first { $0.midi == 63 })
        XCTAssertEqual(eFlat.step % 7, 2)   // E
        XCTAssertEqual(eFlat.alter, -1)
        XCTAssertEqual(ScoreChord.root(of: "B♭maj7"), 10)
        XCTAssertEqual(ScoreChord.root(of: "F♯dim7"), 6)
    }
}

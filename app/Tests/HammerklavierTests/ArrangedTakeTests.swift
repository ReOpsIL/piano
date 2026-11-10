import Arranger
import AssistantKit
import XCTest
@testable import Hammerklavier

/// Arranged takes through the engine: the MIDI file written for a take is read back by the
/// engine's own reader with every note in place, and an attached MIDI file becomes a take.
@MainActor
final class ArrangedTakeTests: XCTestCase {
    func testATakeSurvivesTheEnginesReader() throws {
        let melody = try NoteText.parse("C5:1 D5 E5 F5 | G5:4", beatsPerBar: 4).notes
        let bass = try NoteText.parse("C3:4 | G2:4", beatsPerBar: 4).notes
        let take = Arrangement(title: "Round trip", tempo: 96, meter: Meter(beats: 4, unit: 4), key: Key(text: "C")!,
                               tracks: [Track(name: "Melody", target: .main, notes: melody),
                                        Track(name: "Bass", target: .pedal, notes: bass)])
        let data = MidiWriter.data(for: take)
        let (notes, info) = try XCTUnwrap(EngineHandle.score(of: data))
        XCTAssertEqual(notes.count, 7)
        XCTAssertTrue(info.has_tempo)
        XCTAssertEqual(info.tempos.0.bpm, 96, accuracy: 0.01)
        XCTAssertEqual(Int(info.numerator), 4)

        let back = try XCTUnwrap(EngineController.arrangement(fromMidi: data, name: "Round trip"))
        XCTAssertEqual(back.tracks.count, 2)
        XCTAssertEqual(back.tempo, 96)
        XCTAssertEqual(back.tracks[0].notes.map(\.midi), melody.map(\.midi))
        XCTAssertEqual(back.tracks[1].notes.map(\.midi), bass.map(\.midi))
        XCTAssertEqual(back.tracks[0].notes.map(\.beat), melody.map(\.beat))
    }

    func testTheTakeToolsAreWellFormedAndListed() {
        let names = AssistantTools.definitions.map(\.function.name)
        for tool in ["write_take", "read_take", "edit_take", "play_take", "save_take"] {
            XCTAssertTrue(names.contains(tool), tool)
            XCTAssertNotEqual(AssistantPanel.toolTitle(tool), "Working…", tool)
        }
        XCTAssertEqual(Set(names).count, names.count, "no tool twice")
    }

    func testReadingATakeOutIsCutToFit() throws {
        let long = (0..<400).map { Note(beat: Double($0) * 0.5, length: 0.5, midi: 60 + $0 % 12) }
        let take = Arrangement(title: "Long", tracks: [Track(name: "Run", notes: long)])
        let json = AssistantTools.takeJSON(take, limit: 500)
        XCTAssertLessThan(json.jsonText.count, 2_000)
        XCTAssertNotNil(json["cut"])
        let full = AssistantTools.takeJSON(take, from: 49, to: 50)
        XCTAssertEqual(full["notes_from_bar"], .int(49))
        XCTAssertNil(full["cut"])
    }
}

@testable import Arranger
import XCTest

final class NoteTextTests: XCTestCase {
    func testNamesAndLengths() throws {
        let parsed = try NoteText.parse("C4:1 E4:0.5 G4 [C4 E4 G4]:2 | r:1 Bb3:1/3 C4 D4 F4:2", beatsPerBar: 4)
        XCTAssertEqual(parsed.warnings, [])
        XCTAssertEqual(parsed.notes.count, 10)
        XCTAssertEqual(parsed.notes[0], Note(beat: 0, length: 1, midi: 60))
        XCTAssertEqual(parsed.notes[2].beat, 1.5)
        XCTAssertEqual(parsed.notes[2].length, 0.5, "a length is kept until changed")
        XCTAssertEqual(parsed.notes[3...5].map(\.beat), [2, 2, 2])
        XCTAssertEqual(parsed.notes[6].midi, 58)
        XCTAssertEqual(parsed.notes[8].beat, 5 + 2.0 / 3, accuracy: 1e-9)
        XCTAssertEqual(parsed.end, 8, accuracy: 1e-9)
    }

    func testTiesJoinAcrossTheBarLine() throws {
        let parsed = try NoteText.parse("r:2 F4:2~ | F4:1 G4:3", beatsPerBar: 4)
        XCTAssertEqual(parsed.notes.count, 2)
        XCTAssertEqual(parsed.notes[0], Note(beat: 2, length: 3, midi: 65))
    }

    func testVelocitiesAndDynamics() throws {
        let parsed = try NoteText.parse("C4:1@100 D4 E4@p F4", beatsPerBar: 4)
        XCTAssertEqual(parsed.notes.map(\.velocity), [100, 100, 55, 55])
    }

    func testABarThatDoesNotAddUpIsReported() throws {
        let parsed = try NoteText.parse("C4:1 D4 E4 | F4:1 G4", beatsPerBar: 4)
        XCTAssertEqual(parsed.warnings.count, 0, "a short first bar is a pickup")
        let wrong = try NoteText.parse("C4:1 D4 E4 F4 | G4:1 A4 B4 | C5:4", beatsPerBar: 4)
        XCTAssertEqual(wrong.warnings.count, 1)
        XCTAssertTrue(wrong.warnings[0].contains("bar 2"))
    }

    func testMistakesSayWhere() {
        XCTAssertThrowsError(try NoteText.parse("C4:1 | H4:1", beatsPerBar: 4)) { error in
            XCTAssertTrue("\(error)".contains("bar 2"))
            XCTAssertTrue("\(error)".contains("H4"))
        }
        XCTAssertThrowsError(try NoteText.parse("C4:x", beatsPerBar: 4))
        XCTAssertThrowsError(try NoteText.parse("[C4 E4", beatsPerBar: 4))
    }

    func testDrumNames() throws {
        let parsed = try NoteText.parse("[kick hat]:0.5 hat [snare hat] hat", beatsPerBar: 4, drums: true)
        XCTAssertEqual(parsed.notes.map(\.midi), [36, 42, 42, 38, 42, 42])
        XCTAssertThrowsError(try NoteText.parse("kick:1", beatsPerBar: 4, drums: false))
    }

    func testWritingAndReadingBackGivesTheSameNotes() throws {
        let source = "C4:1.5 D4:0.5 [E4 G4]:2 | F4:4~ | F4:1 r:1 A3:1/3 B3 C4 D4:1"
        let notes = try NoteText.parse(source, beatsPerBar: 4).notes
        let track = Track(name: "Tune", notes: notes)
        let voices = NoteText.text(of: track, beatsPerBar: 4, key: Key(), bars: 3)
        XCTAssertEqual(voices.count, 1)
        let back = try NoteText.parse(voices[0], beatsPerBar: 4)
        XCTAssertEqual(back.warnings, [])
        XCTAssertEqual(back.notes.map(\.midi), notes.map(\.midi))
        for (a, b) in zip(back.notes, notes) {
            XCTAssertEqual(a.beat, b.beat, accuracy: 1e-9)
            XCTAssertEqual(a.length, b.length, accuracy: 1e-9)
        }
    }

    func testAHeldNoteUnderAMovingLineNeedsTwoVoices() throws {
        let notes = [Note(beat: 0, length: 4, midi: 48)] + (0..<4).map { Note(beat: Double($0), length: 1, midi: 60 + $0 * 2) }
        let voices = NoteText.text(of: Track(name: "Piano", notes: notes), beatsPerBar: 4, key: Key(), bars: 1)
        XCTAssertEqual(voices.count, 2)
        var all: [Note] = []
        for voice in voices { all += try NoteText.parse(voice, beatsPerBar: 4).notes }
        XCTAssertEqual(Set(all), Set(notes))
    }

    func testARangeOfBarsReadsAlone() throws {
        let notes = (0..<16).map { Note(beat: Double($0) * 0.5, length: 0.5, midi: 60 + $0 % 5, velocity: 100) }
        let text = NoteText.text(of: Track(name: "Run", notes: notes), beatsPerBar: 4, key: Key(), bars: 2, fromBar: 2, toBar: 2)
        let back = try NoteText.parse(text[0], start: 4, beatsPerBar: 4)
        XCTAssertEqual(back.notes, notes.filter { $0.beat >= 4 })
    }

    func testAPlayedLegatoIsWrittenWithoutTinyRests() {
        let played = [Note(beat: 0, length: 0.979, midi: 72), Note(beat: 1, length: 0.479, midi: 71), Note(beat: 1.5, length: 2.5, midi: 69)]
        let text = NoteText.text(of: Track(name: "Tune", notes: played), beatsPerBar: 4, key: Key(), bars: 1)
        XCTAssertEqual(text, ["C5:1 B4:0.5 A4:2.5"])
    }

    func testFlatKeysAreSpelledWithFlats() {
        let track = Track(name: "T", notes: [Note(beat: 0, length: 4, midi: 70)])
        XCTAssertEqual(NoteText.text(of: track, beatsPerBar: 4, key: Key(text: "F")!, bars: 1)[0], "Bb4:4")
        XCTAssertEqual(NoteText.text(of: track, beatsPerBar: 4, key: Key(text: "E")!, bars: 1)[0], "A#4:4")
    }
}

final class TheoryTests: XCTestCase {
    func testPitchNames() {
        XCTAssertEqual(Pitch.midi("C4"), 60)
        XCTAssertEqual(Pitch.midi("Bb3"), 58)
        XCTAssertEqual(Pitch.midi("F#5"), 78)
        XCTAssertEqual(Pitch.midi("E♭2"), 39)
        XCTAssertEqual(Pitch.midi("A0"), 21)
        XCTAssertNil(Pitch.midi("C"))
        XCTAssertNil(Pitch.midi("H2"))
        XCTAssertEqual(Pitch.name(61, flats: true), "Db4")
    }

    func testKeys() {
        XCTAssertEqual(Key(text: "D minor"), Key(tonic: 2, mode: .minor))
        XCTAssertEqual(Key(text: "Bbm"), Key(tonic: 10, mode: .minor))
        XCTAssertEqual(Key(text: "F# major"), Key(tonic: 6, mode: .major))
        XCTAssertEqual(Key(text: "E dorian"), Key(tonic: 4, mode: .dorian))
        XCTAssertEqual(Key(tonic: 2, mode: .minor).fifths, -1)
        XCTAssertEqual(Key(tonic: 7, mode: .major).fifths, 1)
        XCTAssertEqual(Key(tonic: 3, mode: .major).fifths, -3)
        XCTAssertEqual(Key.fromSignature(fifths: -3, minor: true), Key(tonic: 0, mode: .minor))
        XCTAssertNil(Key(text: "Q major"))
    }

    func testChordSymbols() {
        XCTAssertEqual(ChordSymbol("C")?.pitchClasses, [0, 4, 7])
        XCTAssertEqual(ChordSymbol("Am7")?.pitchClasses, [9, 0, 4, 7])
        XCTAssertEqual(ChordSymbol("F#m7b5")?.intervals, [0, 3, 6, 10])
        XCTAssertEqual(ChordSymbol("Bb7(#11)")?.intervals, [0, 4, 7, 10, 18])
        XCTAssertEqual(ChordSymbol("G7b9")?.intervals, [0, 4, 7, 10, 13])
        XCTAssertEqual(ChordSymbol("Ebmaj7")?.root, 3)
        XCTAssertEqual(ChordSymbol("CΔ")?.intervals, [0, 4, 7, 11])
        XCTAssertEqual(ChordSymbol("G/B")?.bass, 11)
        XCTAssertEqual(ChordSymbol("C6/9")?.intervals, [0, 4, 7, 9, 14])
        XCTAssertEqual(ChordSymbol("Dsus4")?.intervals, [0, 5, 7])
        XCTAssertEqual(ChordSymbol("Bdim7")?.seventh, 9)
        XCTAssertNil(ChordSymbol("Hello"))
    }

    func testChordCharts() throws {
        let changes = try ChordChart.parse("| C | Am7 | Dm7 G7 | % |", beatsPerBar: 4)
        XCTAssertEqual(changes.map(\.symbol), ["C", "Am7", "Dm7", "G7", "Dm7", "G7"])
        XCTAssertEqual(changes.map(\.beat), [0, 4, 8, 10, 12, 14])
        let given = try ChordChart.parse("C:3 G7:1 | C", beatsPerBar: 4)
        XCTAssertEqual(given.map(\.beat), [0, 3, 4])
        XCTAssertThrowsError(try ChordChart.parse("C | Xyz", beatsPerBar: 4))
        XCTAssertEqual(ChordChart.text(changes, beatsPerBar: 4, bars: 4), "C | Am7 | Dm7 G7 | Dm7 G7")
    }
}

final class TransformTests: XCTestCase {
    private func tune() throws -> Arrangement {
        // C major: melody and a left hand, four bars.
        let melody = try NoteText.parse("E4:1 D4 C4 D4 | E4 E4 E4:2 | D4:1 D4 D4:2 | E4:1 G4 G4:2", beatsPerBar: 4).notes
        let left = try NoteText.parse("[C3 G3]:4 | [C3 G3]:4 | [G2 G3]:4 | [C3 G3]:4", beatsPerBar: 4).notes
        return Arrangement(title: "Tune", tempo: 100, key: Key(text: "C")!,
                           tracks: [Track(name: "Piano right hand", notes: melody), Track(name: "Piano left hand", notes: left)],
                           chords: try ChordChart.parse("C | C | G7 | C", beatsPerBar: 4))
    }

    func testTransposeMovesNotesKeyAndChords() throws {
        var a = try tune()
        try a.transpose(2)
        XCTAssertEqual(a.tracks[0].notes[0].midi, 66)
        XCTAssertEqual(a.key, Key(tonic: 2, mode: .major))
        XCTAssertEqual(a.chords.map(\.symbol), ["D", "A7", "D"])
        var flat = try tune()
        try flat.transpose(-2)
        XCTAssertEqual(flat.chords.map(\.symbol), ["Bb", "F7", "Bb"])
    }

    func testMajorToMinorMapsTheThirdSixthAndSeventh() throws {
        var a = try tune()
        try a.changeKey(to: Key(text: "C minor")!)
        XCTAssertEqual(a.tracks[0].notes[0].midi, 63, "E becomes Eb")
        XCTAssertEqual(a.tracks[0].notes[1].midi, 62, "D stays")
        XCTAssertEqual(a.key.mode, .minor)
        XCTAssertEqual(a.chords.first?.symbol, "Cm")
        var moved = try tune()
        try moved.changeKey(to: Key(text: "A minor")!)
        XCTAssertEqual(moved.tracks[0].notes[0].midi, 60, "E4 in C major is C4 in A minor, three below")
    }

    func testSwingMovesOffbeatsAndCanBeTakenOut() throws {
        var a = Arrangement(tracks: [Track(name: "Eighths", notes: (0..<8).map { Note(beat: Double($0) * 0.5, length: 0.5, midi: 60) })])
        try a.swing(ratio: 2.0 / 3)
        XCTAssertEqual(a.tracks[0].notes[1].beat, 2.0 / 3, accuracy: 1e-9)
        XCTAssertEqual(a.tracks[0].notes[0].length, 2.0 / 3, accuracy: 1e-9)
        XCTAssertEqual(a.tracks[0].notes[2].beat, 1, accuracy: 1e-9)
        try a.swing(ratio: 0.5, from: 2.0 / 3)
        XCTAssertEqual(a.tracks[0].notes[1].beat, 0.5, accuracy: 1e-9)
    }

    func testStretchAndBars() throws {
        var a = try tune()
        try a.stretch(2)
        XCTAssertEqual(a.barCount, 8)
        XCTAssertEqual(a.chords[1].beat, 16)
        var b = try tune()
        try b.keepBars(from: 3, to: 4)
        XCTAssertEqual(b.barCount, 2)
        XCTAssertEqual(b.tracks[0].notes[0].midi, 62)
        XCTAssertEqual(b.chords.first?.symbol, "G7")
        XCTAssertEqual(b.chords.first?.beat, 0)
    }

    func testHands() throws {
        var a = try tune()
        try a.keepHand(right: true)
        XCTAssertEqual(a.tracks.map(\.name), ["Piano right hand"])
        // One track across the keyboard is split at middle C.
        var b = Arrangement(tracks: [Track(name: "Piano", notes: try tune().tracks.flatMap(\.notes))])
        try b.keepHand(right: false)
        XCTAssertEqual(b.tracks.count, 1)
        XCTAssertTrue(b.tracks[0].notes.allSatisfy { $0.midi < 60 })
    }

    func testSimplifyGivesATuneAndASimpleLeftHand() throws {
        var a = try tune()
        a.tracks[0].notes.append(Note(beat: 0, length: 1, midi: 55))
        a.tracks[0].notes.append(Note(beat: 0.9, length: 0.1, midi: 65))  // a grace note
        try a.simplify(level: 3)
        XCTAssertEqual(a.tracks.count, 2)
        let tune = a.tracks[0].notes
        XCTAssertFalse(tune.contains { $0.midi == 65 }, "ornaments go")
        XCTAssertFalse(tune.contains { $0.midi == 55 }, "only the top line stays")
        let roots = a.tracks[1].notes
        XCTAssertEqual(roots.count, 3, "a root a chord")
        XCTAssertEqual(roots.map { $0.midi % 12 }, [0, 7, 0])
    }

    func testDetectChords() throws {
        var a = try tune()
        a.tracks[1].notes = try NoteText.parse("[C3 E3 G3]:4 | [A2 C3 E3]:4 | [G2 B2 D3 F3]:4 | [C3 E3 G3]:4", beatsPerBar: 4).notes
        a.chords = []
        a.detectChords(every: 4)
        XCTAssertEqual(a.chords.map(\.symbol), ["C", "Am", "G7", "C"])
    }

    func testCompStyles() throws {
        for style in ["block", "shell", "rootless", "ballad", "stride", "bossa", "arpeggio", "walking"] {
            var a = try tune()
            try a.comp(style: style, target: .lower)
            XCTAssertEqual(a.tracks.count, 3, style)
            let comp = a.tracks[2]
            XCTAssertEqual(comp.target, .lower)
            XCTAssertFalse(comp.notes.isEmpty, style)
            XCTAssertTrue(comp.notes.allSatisfy { $0.end <= 16 + 1e-6 }, "\(style) stays inside the tune")
            XCTAssertTrue(comp.notes.allSatisfy { (24...84).contains($0.midi) }, "\(style) range")
        }
        var a = try tune()
        try a.comp(style: "rootless")
        // Over G7 the rootless voicing has the third (B) and seventh (F) and no root.
        let overG7 = Set(a.tracks[2].notes.filter { $0.beat >= 8 && $0.beat < 12 }.map { $0.midi % 12 })
        XCTAssertTrue(overG7.contains(11) && overG7.contains(5))
        XCTAssertFalse(overG7.contains(7))
        // Comping again with the same style replaces the track.
        try a.comp(style: "rootless")
        XCTAssertEqual(a.tracks.count, 3)
    }

    func testUnknownTracksSayWhichThereAre() throws {
        var a = try tune()
        XCTAssertThrowsError(try a.octave(1, tracks: ["Guitar"])) { error in
            XCTAssertTrue("\(error)".contains("Piano right hand"))
        }
    }
}

final class FileTests: XCTestCase {
    func testMidiFileHasTheMarkersTempoAndNotes() throws {
        var arrangement = Arrangement(title: "Test", tempo: 90, meter: Meter(beats: 3, unit: 4), key: Key(text: "F")!)
        arrangement.tracks = [
            Track(name: "Tune", target: .main, notes: [Note(beat: 0, length: 1, midi: 65, velocity: 90)]),
            Track(name: "Bass", target: .pedal, notes: [Note(beat: 0, length: 3, midi: 41)], sustain: [PedalSpan(start: 0, end: 3)]),
            Track(name: "Drums", target: .lower, isDrums: true, notes: [Note(beat: 1, length: 0.5, midi: 38)]),
        ]
        let bytes = [UInt8](MidiWriter.data(for: arrangement))
        XCTAssertEqual(Array(bytes[0..<4]), Array("MThd".utf8))
        XCTAssertEqual(bytes[9], 1, "format 1")
        XCTAssertEqual(bytes[11], 4, "a head track and three more")
        let text = String(decoding: bytes, as: UTF8.self)
        XCTAssertTrue(text.contains("hk:part=main"))
        XCTAssertTrue(text.contains("hk:part=pedal"))
        XCTAssertTrue(text.contains("hk:part=lower"))
        // 90 BPM = 666667 microseconds a beat.
        XCTAssertTrue(bytes.windowContains([0xFF, 0x51, 3, 0x0A, 0x2C, 0x2B]))
        XCTAssertTrue(bytes.windowContains([0xFF, 0x58, 4, 3, 2]))
        XCTAssertTrue(bytes.windowContains([0xFF, 0x59, 2, 0xFF, 0]), "one flat, major")
        XCTAssertTrue(bytes.windowContains([0x99, 38]), "drums on channel 10")
        XCTAssertTrue(bytes.windowContains([0xB1, 64, 127]), "the bass track's pedal")
    }

    func testMusicXML() throws {
        let xml = """
        <?xml version="1.0" encoding="UTF-8"?>
        <score-partwise version="3.1">
          <work><work-title>Little Tune</work-title></work>
          <part-list><score-part id="P1"><part-name>Piano</part-name></score-part></part-list>
          <part id="P1">
            <measure number="1">
              <attributes><divisions>2</divisions><key><fifths>-1</fifths><mode>major</mode></key>
                <time><beats>3</beats><beat-type>4</beat-type></time><staves>2</staves></attributes>
              <direction><sound tempo="84"/></direction>
              <harmony><root><root-step>F</root-step></root><kind>major</kind></harmony>
              <note><pitch><step>A</step><octave>4</octave></pitch><duration>2</duration><voice>1</voice><staff>1</staff></note>
              <note><pitch><step>B</step><alter>-1</alter><octave>4</octave></pitch><duration>1</duration><voice>1</voice><staff>1</staff></note>
              <note><grace/><pitch><step>D</step><octave>5</octave></pitch><voice>1</voice><staff>1</staff></note>
              <note><pitch><step>C</step><octave>5</octave></pitch><duration>3</duration><tie type="start"/><voice>1</voice><staff>1</staff></note>
              <backup><duration>6</duration></backup>
              <note><pitch><step>F</step><octave>3</octave></pitch><duration>6</duration><voice>5</voice><staff>2</staff></note>
              <note><chord/><pitch><step>C</step><octave>4</octave></pitch><duration>6</duration><voice>5</voice><staff>2</staff></note>
            </measure>
            <measure number="2">
              <harmony><root><root-step>C</root-step></root><kind>dominant</kind></harmony>
              <note><pitch><step>C</step><octave>5</octave></pitch><duration>2</duration><tie type="stop"/><voice>1</voice><staff>1</staff></note>
              <note><rest/><duration>4</duration><voice>1</voice><staff>1</staff></note>
              <backup><duration>6</duration></backup>
              <note><pitch><step>E</step><octave>3</octave></pitch><duration>6</duration><voice>5</voice><staff>2</staff></note>
            </measure>
          </part>
        </score-partwise>
        """
        let a = try MusicXMLReader.read(Data(xml.utf8))
        XCTAssertEqual(a.title, "Little Tune")
        XCTAssertEqual(a.tempo, 84)
        XCTAssertEqual(a.meter, Meter(beats: 3, unit: 4))
        XCTAssertEqual(a.key, Key(tonic: 5, mode: .major))
        XCTAssertEqual(a.tracks.map(\.name), ["Piano right hand", "Piano left hand"])
        let right = a.tracks[0].notes
        XCTAssertEqual(right.map(\.midi), [69, 70, 72], "the grace note is left out")
        XCTAssertEqual(right[2].beat, 1.5)
        XCTAssertEqual(right[2].length, 2.5, "the tie is joined")
        let left = a.tracks[1].notes
        XCTAssertEqual(left.map(\.midi), [53, 60, 52])
        XCTAssertEqual(left[2].beat, 3)
        XCTAssertEqual(a.chords, [ChordChange(beat: 0, symbol: "F"), ChordChange(beat: 3, symbol: "C7")])
    }

    func testNotMusicXML() {
        XCTAssertThrowsError(try MusicXMLReader.read(Data("hello".utf8)))
    }
}

private extension Array where Element == UInt8 {
    func windowContains(_ pattern: [UInt8]) -> Bool {
        guard pattern.count <= count else { return false }
        return (0...(count - pattern.count)).contains { Array(self[$0..<($0 + pattern.count)]) == pattern }
    }
}

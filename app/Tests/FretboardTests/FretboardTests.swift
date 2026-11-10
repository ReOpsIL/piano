@testable import Fretboard
import XCTest

final class TuningTests: XCTestCase {
    func testTuningsMatchTheEngine() {
        // GuitarInstrument.cpp: kClassical / kSteel and kUpright / kElectric.
        XCTAssertEqual(Tuning.standard.strings, [40, 45, 50, 55, 59, 64])
        XCTAssertEqual(Tuning.bass.strings, [28, 33, 38, 43])
        XCTAssertEqual(Tuning.ofGuitarType(0), .standard)
        XCTAssertEqual(Tuning.ofGuitarType(2), .bass)
        XCTAssertEqual(Tuning.ofGuitarType(3), .bass)
        XCTAssertEqual(Tuning.ofGuitarType(8), .standard)
    }

    func testOtherTunings() {
        XCTAssertEqual(Tuning.dropD.stringNames, ["D", "A", "D", "G", "B", "E"])
        XCTAssertEqual(Tuning.dadgad.stringNames, ["D", "A", "D", "G", "A", "D"])
        XCTAssertEqual(Tuning.openG.stringNames, ["D", "G", "D", "G", "B", "D"])
        XCTAssertEqual(Tuning.sevenString.stringNames, ["B", "E", "A", "D", "G", "B", "E"])
        XCTAssertEqual(Tuning.fiveStringBass.stringNames, ["B", "E", "A", "D", "G"])
        XCTAssertTrue(Tuning.bass.isBass)
        XCTAssertTrue(Tuning.fiveStringBass.isBass)
        XCTAssertFalse(Tuning.sevenString.isBass)
        XCTAssertFalse(Tuning.dropD.isBass)
        XCTAssertEqual(Set(Tuning.all.map(\.id)).count, Tuning.all.count, "ids are unique")
        XCTAssertEqual(Tuning.named("dadgad"), .dadgad)
        XCTAssertEqual(Tuning.named("nonsense"), .standard)
    }

    func testFittingMovesByOctaves() {
        XCTAssertEqual(Tuning.standard.fitted(30, frets: 22).midi, 42)
        XCTAssertEqual(Tuning.standard.fitted(30, frets: 22).octaves, 1)
        XCTAssertEqual(Tuning.standard.fitted(100, frets: 22).midi, 76)
        XCTAssertEqual(Tuning.standard.fitted(100, frets: 22).octaves, -2)
        XCTAssertEqual(Tuning.standard.fitted(60, frets: 22).octaves, 0)
    }
}

final class FingeringTests: XCTestCase {
    private func check(_ places: [FretPosition], play pitches: [Int], on tuning: Tuning, file: StaticString = #filePath, line: UInt = #line) {
        XCTAssertEqual(places.count, pitches.count, file: file, line: line)
        for (place, pitch) in zip(places, pitches) {
            XCTAssertEqual(place.midi, pitch + 12 * place.octaveShift, file: file, line: line)
            XCTAssertEqual(tuning.note(string: place.string, fret: place.fret), place.midi, file: file, line: line)
        }
    }

    func testScaleRunStaysInOnePosition() {
        let scale = [60, 62, 64, 65, 67, 69, 71, 72]  // C major from middle C
        let places = Fingering.line(scale, tuning: .standard)
        check(places, play: scale, on: .standard)
        XCTAssertEqual(Set(places.compactMap(\.hand)).count, 1, "no shift: \(places.map { "\($0.string):\($0.fret)" })")
        let held = places.map(\.fret).filter { $0 > 0 }
        XCTAssertLessThanOrEqual(held.max()! - held.min()!, 4)
        XCTAssertTrue(places.allSatisfy { !$0.isTransposed })
    }

    func testScaleUpAndDownStaysPut() {
        let scale = [55, 57, 59, 60, 62, 64, 66, 67, 66, 64, 62, 60, 59, 57, 55]  // G major, up and down
        let places = Fingering.line(scale, tuning: .standard)
        check(places, play: scale, on: .standard)
        XCTAssertEqual(Set(places.compactMap(\.hand)).count, 1)
    }

    func testOpenPositionLineUsesOpenStrings() {
        // E minor pentatonic in the first position: the open strings are the natural fingering.
        let line = [40, 43, 45, 47, 50, 52]
        let places = Fingering.line(line, tuning: .standard)
        check(places, play: line, on: .standard)
        XCTAssertGreaterThanOrEqual(places.filter { $0.fret == 0 }.count, 3)
        XCTAssertTrue(places.allSatisfy { $0.fret <= 3 })
    }

    func testFingersMatchThePosition() {
        let places = Fingering.line([67, 69, 71, 72], tuning: .standard)
        for place in places where place.fret > 0 {
            let hand = try! XCTUnwrap(place.hand)
            XCTAssertEqual(place.finger, min(max(place.fret - hand + 1, 1), 4))
        }
    }

    func testStartHandKeepsTheLineNearby() {
        // A4 can be played at the fifth fret of the high E or the tenth of the B: from the
        // twelfth position, the B string is nearer.
        let near = Fingering.line([69], tuning: .standard, startHand: 10)
        XCTAssertEqual(near.first?.fret, 10)
        let low = Fingering.line([69], tuning: .standard, startHand: 5)
        XCTAssertEqual(low.first?.fret, 5)
    }

    func testOutOfRangeNotesAreMovedAndMarked() {
        let places = Fingering.line([24, 60, 110], tuning: .standard, frets: 22)
        XCTAssertEqual(places.count, 3)
        XCTAssertGreaterThan(places[0].octaveShift, 0)
        XCTAssertEqual(places[1].octaveShift, 0)
        XCTAssertLessThan(places[2].octaveShift, 0)
        for place in places {
            XCTAssertTrue((0...22).contains(place.fret))
            XCTAssertEqual(Tuning.standard.note(string: place.string, fret: place.fret), place.midi)
        }
        XCTAssertTrue(places[0].isTransposed)
    }

    func testFretLimitIsRespected() {
        let places = Fingering.line([84, 86, 88], tuning: .standard, frets: 12)
        XCTAssertTrue(places.allSatisfy { $0.fret <= 12 })
        XCTAssertTrue(places.allSatisfy(\.isTransposed))
    }

    func testBassLine() {
        // A walking line on a four-string bass.
        let walk = [28, 31, 33, 35, 36, 38, 40, 43]
        let places = Fingering.line(walk, tuning: .bass)
        check(places, play: walk, on: .bass)
        XCTAssertTrue(places.allSatisfy { $0.string < 4 })
        XCTAssertTrue(places.allSatisfy { !$0.isTransposed })
        // A low B below the four-string's E is moved up; the five-string has it.
        XCTAssertTrue(Fingering.line([23], tuning: .bass)[0].isTransposed)
        let five = Fingering.line([23], tuning: .fiveStringBass)[0]
        XCTAssertFalse(five.isTransposed)
        XCTAssertEqual(five.string, 0)
        XCTAssertEqual(five.fret, 0)
    }

    func testEmptyLine() {
        XCTAssertTrue(Fingering.line([], tuning: .standard).isEmpty)
        XCTAssertTrue(Fingering.together([], tuning: .standard).isEmpty)
    }

    func testNotesTogetherTakeTheirOwnStrings() {
        let notes = [48, 52, 55, 60]  // C E G C
        let places = Fingering.together(notes, tuning: .standard)
        XCTAssertEqual(places.map(\.midi), notes)
        XCTAssertEqual(Set(places.map(\.string)).count, notes.count)
        XCTAssertEqual(places.map(\.string), places.map(\.string).sorted())
        let held = places.map(\.fret).filter { $0 > 0 }
        XCTAssertLessThanOrEqual((held.max() ?? 0) - (held.min() ?? 0), 3)
    }

    func testMoreNotesThanStringsKeepsTheTop() {
        let places = Fingering.together([28, 33, 38, 43, 47, 52], tuning: .bass)
        XCTAssertEqual(places.count, 4)
        XCTAssertEqual(places.map(\.midi), [38, 43, 47, 52])
    }
}

final class GripTests: XCTestCase {
    private func chord(_ symbol: String) -> GuitarChord {
        guard let chord = GuitarChord(symbol: symbol) else {
            XCTFail("cannot read \(symbol)")
            return GuitarChord(root: 0, kind: .major)
        }
        return chord
    }

    private func grip(_ symbol: String, tuning: Tuning = .standard, hand: Int? = nil) -> Grip {
        guard let grip = GripChooser.grip(for: chord(symbol), tuning: tuning, handFret: hand) else {
            XCTFail("no grip for \(symbol)")
            return Grip(frets: [], tuning: tuning)
        }
        return grip
    }

    private func assertGood(_ symbol: String, tuning: Tuning = .standard, file: StaticString = #filePath, line: UInt = #line) {
        let chord = chord(symbol)
        let grip = grip(symbol, tuning: tuning)
        XCTAssertTrue(grip.isPlayable, "\(symbol): \(grip.tab)", file: file, line: line)
        XCTAssertLessThanOrEqual(grip.span, 4, file: file, line: line)
        XCTAssertLessThanOrEqual(grip.fingersNeeded, 4, file: file, line: line)
        XCTAssertLessThanOrEqual(grip.frets.count, tuning.stringCount, file: file, line: line)
        XCTAssertTrue(grip.classes.isSubset(of: chord.classes), "\(symbol) \(grip.tab) has foreign notes", file: file, line: line)
        let needed = chord.classes.subtracting(chord.optionalClasses)
        XCTAssertTrue(needed.isSubset(of: grip.classes), "\(symbol) \(grip.tab) misses notes", file: file, line: line)
        XCTAssertEqual(grip.bass.map { $0 % 12 }, chord.bass, "\(symbol) \(grip.tab): bass", file: file, line: line)
        for (string, note) in grip.notes.enumerated() {
            if let note, let fret = grip.frets[string] { XCTAssertEqual(note, tuning.strings[string] + fret, file: file, line: line) }
        }
    }

    func testCommonChordsArePlayableWithTheRightNotes() {
        for symbol in ["C", "G", "Am", "F", "B♭7", "Cmaj7", "D", "E", "Em", "Dm", "A7", "Bm", "F♯m", "E♭"] {
            assertGood(symbol)
        }
    }

    func testOpenShapesAreTheBandsOwn() {
        XCTAssertEqual(grip("C").tab, "x32010")
        XCTAssertEqual(grip("G").tab, "320003")
        XCTAssertEqual(grip("Am").tab, "x02210")
        XCTAssertEqual(grip("Cmaj7").tab, "x32000")
        XCTAssertEqual(grip("E").tab, "022100")
        XCTAssertEqual(grip("D7").tab, "xx0212")
        // The fretboard and the band's guitarist play the same shapes.
        for symbol in ["C", "G", "Am", "E7", "Dm7", "Fmaj7", "Asus4"] {
            let chord = chord(symbol)
            XCTAssertEqual(grip(symbol).frets, BandGrips.frets(for: chord, family: .open, handFret: 0), symbol)
        }
    }

    func testBarreChordsWhereThereIsNoOpenShape() {
        let bb7 = grip("B♭7")
        XCTAssertNotNil(bb7.barre, bb7.tab)
        XCTAssertTrue(bb7.isPlayable)
        let fsharpMinor = grip("F♯m")
        XCTAssertNotNil(fsharpMinor.barre, fsharpMinor.tab)
    }

    func testHandStaysNearby() {
        // Bb on the A string at the first fret, or the E string at the sixth: from the sixth
        // position, the E-string shape.
        let low = grip("B♭7", hand: 1)
        let high = grip("B♭7", hand: 6)
        XCTAssertLessThan(low.lowestFret, high.lowestFret)
        XCTAssertEqual(high.lowestFret, 6)
    }

    func testSlashChordPutsItsBassLowest() {
        let grip = grip("C/E")
        XCTAssertEqual(grip.bass.map { $0 % 12 }, 4, grip.tab)
        assertGood("C/E")
        assertGood("D/F♯")
        assertGood("G/B")
    }

    func testGripFromHeldNotes() {
        // C major held as a pianist would: C3 E3 G3 C4.
        let grip = try! XCTUnwrap(GripChooser.grip(forPitches: [48, 52, 55, 60]))
        XCTAssertEqual(grip.tab, "x32010")
        XCTAssertEqual(grip.chord?.name, "C")
        // E in the bass: C/E.
        let inverted = try! XCTUnwrap(GripChooser.grip(forPitches: [52, 55, 60]))
        XCTAssertEqual(inverted.bass.map { $0 % 12 }, 4, inverted.tab)
        // An added ninth the band's C shape lacks is still gripped.
        let add9 = try! XCTUnwrap(GripChooser.grip(forPitches: [48, 50, 52, 55]))
        XCTAssertTrue(add9.classes.isSuperset(of: [0, 2, 4]), add9.tab)
        // A power chord is two notes, gripped as they are.
        let power = try! XCTUnwrap(GripChooser.grip(forPitches: [40, 47]))
        XCTAssertEqual(power.classes, [4, 11])
        XCTAssertEqual(power.bass.map { $0 % 12 }, 4)
    }

    func testOtherTunings() {
        for tuning in [Tuning.dropD, .dadgad, .openG, .sevenString] {
            for symbol in ["C", "G", "D", "Am", "Em"] {
                assertGood(symbol, tuning: tuning)
            }
        }
        // Open G: the open strings are a G chord. The low D is left out, so G is in the bass.
        XCTAssertEqual(grip("G", tuning: .openG).frets, [nil, 0, 0, 0, 0, 0])
    }

    func testBassGrips() {
        for tuning in [Tuning.bass, .fiveStringBass] {
            for symbol in ["C", "G", "Am", "F"] {
                let grip = grip(symbol, tuning: tuning)
                XCTAssertTrue(grip.isPlayable, "\(symbol) on \(tuning.name): \(grip.tab)")
                XCTAssertEqual(grip.bass.map { $0 % 12 }, chord(symbol).root, "\(symbol) on \(tuning.name): \(grip.tab)")
                XCTAssertEqual(grip.frets.count, tuning.stringCount)
            }
        }
    }

    func testGripShape() {
        let f = Grip(frets: [1, 3, 3, 2, 1, 1], tuning: .standard)
        XCTAssertEqual(f.barre?.fret, 1)
        XCTAssertEqual(f.barre?.from, 0)
        XCTAssertEqual(f.barre?.to, 5)
        XCTAssertEqual(f.fingersNeeded, 4)
        XCTAssertEqual(f.boxStart(), 1)
        let d = Grip(frets: [nil, nil, 0, 2, 3, 2], tuning: .standard)
        XCTAssertNil(d.barre, "three fingers, no barre")
        let high = Grip(frets: [nil, 7, 9, 9, 9, 7], tuning: .standard)
        XCTAssertEqual(high.boxStart(), 7)
        XCTAssertEqual(high.tab, "x79997")
        XCTAssertFalse(Grip(frets: [1, 2, 3, 4, 5, 6], tuning: .standard).isPlayable)
    }
}

final class ChordReadingTests: XCTestCase {
    func testSymbols() {
        XCTAssertEqual(GuitarChord(symbol: "Bb7"), GuitarChord(root: 10, kind: .dom7))
        XCTAssertEqual(GuitarChord(symbol: "B♭7"), GuitarChord(root: 10, kind: .dom7))
        XCTAssertEqual(GuitarChord(symbol: "F#m7b5"), GuitarChord(root: 6, kind: .halfDim))
        XCTAssertEqual(GuitarChord(symbol: "Cm7♭5"), GuitarChord(root: 0, kind: .halfDim))
        XCTAssertEqual(GuitarChord(symbol: "Cm(maj7)"), GuitarChord(root: 0, kind: .minMaj7))
        XCTAssertEqual(GuitarChord(symbol: "D/F♯"), GuitarChord(root: 2, kind: .major, bass: 6))
        XCTAssertNil(GuitarChord(symbol: "H7"))
        XCTAssertNil(GuitarChord(symbol: "Cwhatever"))
    }

    func testNamesReadBack() {
        for kind in ChordKind.allCases {
            let chord = GuitarChord(root: 3, kind: kind)
            XCTAssertEqual(GuitarChord(symbol: chord.name), chord, chord.name)
        }
    }

    func testChordsFromNotes() {
        XCTAssertEqual(GuitarChord(pitches: [48, 52, 55]), GuitarChord(root: 0, kind: .major))
        XCTAssertEqual(GuitarChord(pitches: [57, 60, 64, 67]), GuitarChord(root: 9, kind: .min7))
        XCTAssertEqual(GuitarChord(pitches: [52, 55, 60]), GuitarChord(root: 0, kind: .major, bass: 4))
        XCTAssertEqual(GuitarChord(pitches: [46, 50, 53, 56])?.name, "B♭7")
        XCTAssertNil(GuitarChord(pitches: [60, 64]), "an interval is not a chord")
    }

    func testKindsMatchTheEngine() {
        XCTAssertEqual(ChordKind.allCases.count, 19, "ChordKind::Count in BandChart.h")
        XCTAssertEqual(ChordKind.of(classes: [0, 4, 7, 10], root: 0), .dom7)
        XCTAssertEqual(ChordKind.of(classes: [0, 3, 6, 9], root: 0), .dim7)
        XCTAssertEqual(ChordKind.of(classes: [0, 4, 7, 9], root: 0), .maj6)
    }
}

final class NeckLayoutTests: XCTestCase {
    func testMarkers() {
        let dotted = (1...24).filter { NeckLayout.markers(at: $0) > 0 }
        XCTAssertEqual(dotted, [3, 5, 7, 9, 12, 15, 17, 19, 21, 24])
        XCTAssertEqual(NeckLayout.markers(at: 12), 2)
        XCTAssertEqual(NeckLayout.markers(at: 7), 1)
    }

    func testFretsCloseUpTowardsTheBody() {
        let neck = NeckLayout(frets: 22, strings: 6)
        XCTAssertEqual(neck.wire(0), 0)
        XCTAssertEqual(neck.wire(22), 1, accuracy: 1e-12)
        let first = neck.wire(1) - neck.wire(0)
        let last = neck.wire(22) - neck.wire(21)
        XCTAssertGreaterThan(first, last)
        XCTAssertGreaterThan(last, first * 0.4, "the high frets stay readable")
        for fret in 1...22 { XCTAssertGreaterThan(neck.spot(fret), neck.wire(fret - 1)) }
        XCTAssertLessThan(neck.spot(0), 0)
    }

    func testLeftHandedMirrors() {
        let right = NeckLayout(frets: 15, strings: 6)
        let left = NeckLayout(frets: 15, strings: 6, leftHanded: true)
        for fret in 0...15 {
            XCTAssertEqual(left.wire(fret), 1 - right.wire(fret), accuracy: 1e-12)
            XCTAssertEqual(left.spot(fret), 1 - right.spot(fret), accuracy: 1e-12)
        }
    }

    func testStringsLowestAtTheBottom() {
        let neck = NeckLayout(frets: 12, strings: 6)
        XCTAssertGreaterThan(neck.string(0), neck.string(5))
        XCTAssertGreaterThan(neck.string(5), 0)
        XCTAssertLessThan(neck.string(0), 1)
    }
}

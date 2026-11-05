import ChordTheory
import XCTest

final class ChordNamerTests: XCTestCase {
    private func name(_ notes: Int...) -> String? {
        ChordNamer.name(of: notes)?.name
    }

    func testNotEnoughNotes() {
        XCTAssertNil(name())
        XCTAssertNil(name(60))
        XCTAssertNil(name(60, 72, 84), "octaves are not a chord")
    }

    func testIntervals() {
        XCTAssertEqual(name(60, 64), "C – E")
        XCTAssertEqual(ChordNamer.name(of: [60, 64])?.alternate, "major 3rd")
        XCTAssertEqual(ChordNamer.name(of: [62, 65])?.alternate, "minor 3rd")
        XCTAssertEqual(name(60, 67), "C5")
        XCTAssertEqual(ChordNamer.name(of: [60, 66])?.alternate, "tritone")
    }

    func testTriads() {
        XCTAssertEqual(name(60, 64, 67), "C")
        XCTAssertEqual(name(60, 63, 67), "Cm")
        XCTAssertEqual(name(60, 63, 66), "Cdim")
        XCTAssertEqual(name(60, 65, 67), "Csus4")
        XCTAssertEqual(name(60, 62, 67), "Csus2")
        XCTAssertEqual(name(62, 66, 69), "D")
        XCTAssertEqual(name(58, 62, 65), "B♭")
    }

    func testAugmentedIsNamedFromTheBass() {
        XCTAssertEqual(name(60, 64, 68), "Caug")
        XCTAssertEqual(name(64, 68, 72), "Eaug")
    }

    func testInversionsAreSlashChords() {
        XCTAssertEqual(name(64, 67, 72), "C/E")
        XCTAssertEqual(name(67, 72, 76), "C/G")
        XCTAssertEqual(name(52, 60, 64, 67), "C/E")
        XCTAssertEqual(name(55, 60, 63, 67), "Cm/G")
    }

    func testVoicingAndOctaveDoublingDoNotMatter() {
        XCTAssertEqual(name(36, 60, 64, 67, 72, 76), "C")
        XCTAssertEqual(name(48, 67, 76), "C")
    }

    func testSevenths() {
        XCTAssertEqual(name(55, 59, 62, 65), "G7")
        XCTAssertEqual(name(60, 64, 67, 71), "Cmaj7")
        XCTAssertEqual(name(60, 63, 67, 70), "Cm7")
        XCTAssertEqual(name(60, 63, 66, 70), "Cm7♭5")
        XCTAssertEqual(name(60, 63, 67, 71), "Cm(maj7)")
        XCTAssertEqual(name(60, 65, 67, 70), "C7sus4")
    }

    func testDiminishedSeventhIsNamedFromTheBass() {
        XCTAssertEqual(name(59, 62, 65, 68), "Bdim7")
        XCTAssertEqual(name(62, 65, 68, 71), "Ddim7")
    }

    func testMissingFifth() {
        XCTAssertEqual(name(60, 64, 70), "C7")
        XCTAssertEqual(name(60, 63, 70), "Cm7")
        XCTAssertEqual(name(60, 64, 71), "Cmaj7")
    }

    func testBassResolvesAmbiguity() {
        XCTAssertEqual(name(60, 64, 67, 69), "C6")
        XCTAssertEqual(ChordNamer.name(of: [60, 64, 67, 69])?.alternate, "Am7/C")
        XCTAssertEqual(name(57, 60, 64, 67), "Am7")
        XCTAssertEqual(ChordNamer.name(of: [57, 60, 64, 67])?.alternate, "C6/A")
    }

    func testExtensions() {
        XCTAssertEqual(name(60, 64, 67, 70, 74), "C9")
        XCTAssertEqual(name(60, 63, 67, 70, 74), "Cm9")
        XCTAssertEqual(name(60, 64, 67, 71, 74), "Cmaj9")
        XCTAssertEqual(name(60, 64, 67, 69, 74), "C6/9")
        XCTAssertEqual(name(60, 64, 67, 74), "Cadd9")
        XCTAssertEqual(name(60, 63, 67, 70, 74, 77), "Cm11")
        XCTAssertEqual(name(60, 64, 67, 70, 74, 81), "C13")
    }

    func testRootlessLookingThirteenth() {
        XCTAssertEqual(name(60, 64, 69, 70), "C13")
    }

    func testAlteredChords() {
        XCTAssertEqual(name(60, 64, 67, 70, 75), "C7♯9")
        XCTAssertEqual(name(60, 64, 67, 70, 73), "C7♭9")
        XCTAssertEqual(name(60, 64, 68, 70), "C7♯5")
        XCTAssertEqual(name(60, 64, 66, 70), "C7♭5")
        XCTAssertEqual(name(60, 64, 67, 70, 78), "C7♯11")
    }

    func testUnnamedClusterGivesNoName() {
        XCTAssertNil(name(60, 61, 62, 63, 64))
    }
}

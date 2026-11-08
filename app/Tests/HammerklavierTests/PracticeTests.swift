import XCTest
@testable import Hammerklavier

/// Marking a section of a take to practise: each marker comes from the playhead, and a marker set
/// past the other end moves that end out of the way instead of squeezing the section.
@MainActor
final class PracticeTests: XCTestCase {
    func testMarkersSetTheSectionFromThePlayhead() {
        let practice = PracticeModel()
        practice.takeLoaded(length: 60)
        XCTAssertFalse(practice.hasSection)
        XCTAssertFalse(practice.loopOn)

        practice.markStart(at: 12)
        practice.markEnd(at: 20)
        XCTAssertEqual(practice.loopStart, 12)
        XCTAssertEqual(practice.loopEnd, 20)
        XCTAssertTrue(practice.hasSection)

        practice.toggleLoop()
        XCTAssertTrue(practice.loopOn)
        practice.clearSection()
        XCTAssertEqual(practice.loopStart, 0)
        XCTAssertEqual(practice.loopEnd, 60)
        XCTAssertFalse(practice.hasSection)
    }

    func testAMarkerPastTheOtherEndMovesItAside() {
        let practice = PracticeModel()
        practice.takeLoaded(length: 60)
        practice.markStart(at: 10)
        practice.markEnd(at: 20)

        practice.markStart(at: 30)  // past the end: the end goes to the end of the take
        XCTAssertEqual(practice.loopStart, 30)
        XCTAssertEqual(practice.loopEnd, 60)

        practice.markEnd(at: 5)  // before the start: the start goes to the start of the take
        XCTAssertEqual(practice.loopStart, 0)
        XCTAssertEqual(practice.loopEnd, 5)

        practice.markEnd(at: 0)  // never shorter than the shortest loop
        XCTAssertEqual(practice.loopEnd, PracticeModel.shortestLoop)
    }

    func testANewTakeForgetsTheSection() {
        let practice = PracticeModel()
        practice.takeLoaded(length: 60)
        practice.markStart(at: 10)
        practice.toggleLoop()
        practice.takeLoaded(length: 30)
        XCTAssertFalse(practice.loopOn)
        XCTAssertEqual(practice.loopStart, 0)
        XCTAssertEqual(practice.loopEnd, 30)
    }

    func testSlowSpeedsAreOffered() {
        XCTAssertEqual(PracticeModel.speeds, [0.25, 0.5, 0.75, 1])
    }
}

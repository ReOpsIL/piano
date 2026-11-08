import XCTest
@testable import Hammerklavier

/// Undo and redo of a sound: a gesture is one step, each part keeps its own, and a new change
/// forgets what could be redone.
@MainActor
final class EditHistoryTests: XCTestCase {
    private let start = Date(timeIntervalSinceReferenceDate: 1000)

    func testAGestureIsOneStepAndAPauseOpensAnother() {
        let history = EditHistory()
        history.willChange(.main, name: "Hardness", at: start) { [0, 0] }
        history.willChange(.main, name: "Hardness", at: start + 0.1) { [1, 0] }  // the same drag
        history.willChange(.main, name: "Mass", at: start + 0.3) { [2, 0] }      // and a macro moving another
        history.willChange(.main, name: "Mass", at: start + 2) { [2, 5] }        // later: a step of its own
        XCTAssertEqual(history.undoName(.main), "Mass")
        XCTAssertEqual(history.undo(.main, current: [2, 9]), [2, 5])
        XCTAssertEqual(history.undo(.main, current: [2, 5]), [0, 0])
        XCTAssertNil(history.undo(.main, current: [0, 0]))
        XCTAssertEqual(history.redo(.main, current: [0, 0]), [2, 5])
        XCTAssertEqual(history.redo(.main, current: [2, 5]), [2, 9])
        XCTAssertFalse(history.canRedo(.main))
    }

    func testANewChangeForgetsTheRedoAndPartsKeepTheirOwn() {
        let history = EditHistory()
        history.willChange(.main, name: "Hardness", at: start) { [0] }
        history.willChange(.coupled, name: "Cutoff", at: start + 0.1) { [7] }  // another part: its own step
        XCTAssertTrue(history.canUndo(.main))
        XCTAssertTrue(history.canUndo(.coupled))
        XCTAssertEqual(history.undo(.main, current: [1]), [0])
        XCTAssertTrue(history.canRedo(.main))
        history.willChange(.main, name: "Mass", at: start + 0.2) { [0] }  // right after an undo: a step of its own
        XCTAssertFalse(history.canRedo(.main))
        XCTAssertEqual(history.undoName(.main), "Mass")
        history.clear(.coupled)
        XCTAssertFalse(history.canUndo(.coupled))
        XCTAssertTrue(history.canUndo(.main))
    }

    func testItKeepsTheLastHundredSteps() {
        let history = EditHistory()
        for i in 0..<150 {
            history.willChange(.main, name: "Step", at: start + Double(i)) { [Float(i)] }
        }
        var oldest: [Float]?
        while let values = history.undo(.main, current: []) { oldest = values }
        XCTAssertEqual(oldest, [50])
    }
}

import XCTest
@testable import Hammerklavier

@MainActor
final class SetListTests: XCTestCase {
    private func model() -> SetListModel {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        return SetListModel(store: PresetStore(directory: folder))
    }

    private func patch(_ name: String) -> PresetReference { PresetReference(kind: .factory, name: name) }

    private func twoSongs(_ sets: SetListModel) {
        sets.addSong(named: "One", first: patch("A"))
        sets.addPatch(patch("B"), to: sets.songs[0].id)
        sets.addSong(named: "Empty", first: nil)
        sets.addSong(named: "Two", first: patch("C"))
    }

    func testSteppingRunsThroughSongsAndSkipsEmptyOnes() {
        let sets = model()
        twoSongs(sets)
        var loaded: [String] = []
        sets.loadPatch = { loaded.append($0.name) }
        XCTAssertTrue(sets.advance(by: 1))
        XCTAssertTrue(sets.advance(by: 1))
        XCTAssertFalse(sets.advance(by: 1), "the end of the set goes nowhere")
        XCTAssertEqual(loaded, ["B", "C"])
        XCTAssertEqual(sets.song?.name, "Two")
        XCTAssertTrue(sets.advance(by: -1))
        XCTAssertEqual(sets.song?.name, "One")
    }

    func testJumpingSongsSkipsEmptyOnes() {
        let sets = model()
        twoSongs(sets)
        var loaded: [String] = []
        sets.loadPatch = { loaded.append($0.name) }
        XCTAssertTrue(sets.jumpSong(by: 1))
        XCTAssertEqual(loaded, ["C"])
        XCTAssertFalse(sets.jumpSong(by: 1))
    }

    func testNextPatchLooksAhead() {
        let sets = model()
        twoSongs(sets)
        XCTAssertEqual(sets.nextPatch?.name, "B")
        sets.advance(by: 1)
        XCTAssertEqual(sets.nextPatch?.name, "C")
    }

    func testSetsSurviveARestart() {
        let folder = FileManager.default.temporaryDirectory.appendingPathComponent(UUID().uuidString)
        let first = SetListModel(store: PresetStore(directory: folder))
        twoSongs(first)
        let second = SetListModel(store: PresetStore(directory: folder))
        XCTAssertEqual(second.songs.map(\.name), ["One", "Empty", "Two"])
        XCTAssertEqual(second.current?.name, "My Set")
    }

    func testDeletingTheCurrentSongLeavesAValidPosition() {
        let sets = model()
        twoSongs(sets)
        sets.jumpSong(by: 1)
        sets.deleteSong(sets.songs[2].id)
        XCTAssertNotNil(sets.song)
    }
}

final class MacroTests: XCTestCase {
    func testEveryMacroNamesARealLiveParameter() {
        let descriptors = Dictionary(uniqueKeysWithValues: ParameterDescriptor.loadAll().map { ($0.id, $0) })
        for instrument in Instrument.allCases {
            let macros = MacroLibrary.macros(for: instrument)
            XCTAssertEqual(macros.count, MacroLibrary.count, "\(instrument)")
            for macro in macros {
                for target in macro.targets {
                    let descriptor = descriptors[target.id]
                    XCTAssertNotNil(descriptor, "\(macro.name) names \(target.id)")
                    XCTAssertEqual(descriptor?.requiresRebuild, false, "\(target.id) would rebuild a model while playing")
                }
            }
        }
    }
}

final class StepControlTests: XCTestCase {
    private func noteOn(_ note: UInt8) -> UMPParser.Message { .init(bytes: (0x90, note, 100), count: 3) }
    private func noteOff(_ note: UInt8) -> UMPParser.Message { .init(bytes: (0x80, note, 0), count: 3) }
    private func pedal(_ value: UInt8) -> UMPParser.Message { .init(bytes: (0xB0, 64, value), count: 3) }

    private final class Counter: @unchecked Sendable {
        private let lock = NSLock()
        private var value = 0
        func add() { lock.lock(); value += 1; lock.unlock() }
        var count: Int { lock.lock(); defer { lock.unlock() }; return value }
    }

    func testAStepNoteFiresOnPressOnly() {
        let router = MIDIEventRouter()
        let steps = Counter()
        router.onStep = { steps.add() }
        router.setStepControl(StepControl(note: 21))
        router.deliver(noteOn(21))
        router.deliver(noteOff(21))
        router.deliver(noteOn(60))
        XCTAssertEqual(steps.count, 1)
    }

    func testTwoQuickPedalTapsStepAndSlowPedallingDoesNot() {
        let router = MIDIEventRouter()
        let steps = Counter()
        router.onStep = { steps.add() }
        router.setStepControl(StepControl(doubleTapPedal: true))
        router.deliver(pedal(127))
        router.deliver(pedal(0))
        router.deliver(pedal(127))
        XCTAssertEqual(steps.count, 1)
        router.deliver(pedal(0))
        Thread.sleep(forTimeInterval: 0.35)
        router.deliver(pedal(127))
        XCTAssertEqual(steps.count, 1)
    }

    func testThePedalDoesNothingUnlessAskedTo() {
        let router = MIDIEventRouter()
        let steps = Counter()
        router.onStep = { steps.add() }
        router.deliver(pedal(127))
        router.deliver(pedal(0))
        router.deliver(pedal(127))
        XCTAssertEqual(steps.count, 0)
    }

    func testLearningTakesTheNextNote() {
        let router = MIDIEventRouter()
        let learned = expectation(description: "learned")
        router.learnStepControl { control in
            XCTAssertEqual(control.note, 40)
            learned.fulfill()
        }
        router.deliver(noteOn(40))
        wait(for: [learned], timeout: 1)
    }
}

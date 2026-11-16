import Accordion
import Testing
@testable import Hammerklavier

/// The Mac keys playing an accordion through `ComputerKeyboard`, the path the piano keys use.
@MainActor
@Suite struct AccordionKeysTests {
    /// A keyboard on the given keypad that writes down what it sends: "+60" on, "-60" off.
    private func keyboard(_ system: AccordionSystem?, rows: Int = 3) -> (ComputerKeyboard, Log) {
        let keys = ComputerKeyboard()
        let log = Log()
        keys.onNoteOn = { note, _ in log.events.append("+\(note)") }
        keys.onNoteOff = { note in log.events.append("-\(note)") }
        keys.onSustain = { down in log.events.append(down ? "sustain" : "release") }
        if let system { keys.useAccordion(system, rows: rows) } else { keys.usePiano() }
        log.events.removeAll()
        return (keys, log)
    }

    final class Log { var events: [String] = [] }

    private func tap(_ keys: ComputerKeyboard, _ label: String) {
        let code = MacKeyboard.rows.flatMap { $0 }.first { $0.label == label }?.code ?? Self.extra[label]!
        _ = keys.handle(code: code, isDown: true)
        _ = keys.handle(code: code, isDown: false)
    }

    private static let extra: [String: UInt16] = ["-": 0x1B, "=": 0x18, "[": 0x21, "]": 0x1E, "space": 0x31]

    @Test func cSystemZigZags() {
        let (keys, log) = keyboard(.cSystem)
        for label in ["1", "Q", "A", "2", "W", "S"] { tap(keys, label) }
        #expect(log.events == ["+48", "-48", "+49", "-49", "+50", "-50", "+51", "-51", "+52", "-52", "+53", "-53"])
    }

    @Test func bayanClimbsUpAndRight() {
        let (keys, log) = keyboard(.bSystem)
        for label in ["A", "W", "3"] { tap(keys, label) }
        #expect(log.events == ["+51", "-51", "+52", "-52", "+53", "-53"])
    }

    @Test func octaveKeysMoveTheButtons() {
        let (keys, log) = keyboard(.cSystem)
        tap(keys, "=")
        tap(keys, "1")
        tap(keys, "-")
        tap(keys, "-")
        tap(keys, "1")
        // Z is free on a three-row box and moves the octave as on the piano.
        tap(keys, "X")
        tap(keys, "1")
        #expect(log.events == ["+60", "-60", "+36", "-36", "+48", "-48"])
        #expect(keys.octaveName == "C3")
    }

    @Test func aHeldButtonEndsOnTheNoteItStarted() {
        let (keys, log) = keyboard(.cSystem)
        _ = keys.handle(code: 0x12, isDown: true)   // 1
        tap(keys, "=")
        _ = keys.handle(code: 0x12, isDown: false)
        #expect(log.events == ["+48", "-48"])
    }

    @Test func fiveRowsPlayRowFourOnZ() {
        let (keys, log) = keyboard(.cSystem, rows: 5)
        tap(keys, "Z")
        #expect(log.events == ["+51", "-51"])
    }

    @Test func spaceIsSustainOnAChromaticBox() {
        let (keys, log) = keyboard(.cSystem)
        tap(keys, "space")
        #expect(log.events == ["sustain", "release"])
    }

    /// On a melodeon the space bar pulls the bellows, and a button held while they turn sounds its
    /// other note.
    @Test func melodeonBellows() {
        let (keys, log) = keyboard(.diatonicGC)
        _ = keys.handle(code: 0x02, isDown: true)   // D: the C row's home button, C4 on the push
        _ = keys.handle(code: 0x31, isDown: true)   // space: pull
        #expect(keys.bellows == .pull)
        _ = keys.handle(code: 0x31, isDown: false)  // push again
        _ = keys.handle(code: 0x02, isDown: false)
        #expect(log.events == ["+60", "-60", "+62", "-62", "+60", "-60"])
        #expect(!log.events.contains("sustain"))
        keys.toggleBellows()
        tap(keys, "E")  // the G row's home button: A3 on the pull
        #expect(log.events.suffix(2) == ["+57", "-57"])
    }

    @Test func pianoKeysAreUnchanged() {
        let (keys, log) = keyboard(nil)
        for label in ["A", "W", "1"] { tap(keys, label) }
        #expect(log.events == ["+60", "-60", "+61", "-61"])
    }

    @Test func changingTheKeypadLetsGo() {
        let (keys, log) = keyboard(.cSystem)
        _ = keys.handle(code: 0x12, isDown: true)
        keys.useAccordion(.bSystem, rows: 3)
        keys.usePiano()
        #expect(log.events == ["+48", "-48"])
        #expect(keys.accordion == nil)
    }
}

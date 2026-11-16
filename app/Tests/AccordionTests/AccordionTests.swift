@testable import Accordion
import XCTest

final class ChromaticLayoutTests: XCTestCase {
    private func names(_ layout: AccordionLayout, row: Int, count: Int = 4) -> [String] {
        layout.row(row).prefix(count).map { AccordionLayout.name(of: $0.push) }
    }

    func testCSystemRows() {
        let layout = AccordionLayout(system: .cSystem, rows: 3)
        XCTAssertEqual(names(layout, row: 0), ["C", "D♯", "F♯", "A"])
        XCTAssertEqual(names(layout, row: 1), ["C♯", "E", "G", "A♯"])
        XCTAssertEqual(names(layout, row: 2), ["D", "F", "G♯", "B"])
        XCTAssertEqual(layout.row(0).first?.push, 48, "row 1 starts on C3")
    }

    func testBSystemRows() {
        let layout = AccordionLayout(system: .bSystem, rows: 3)
        XCTAssertEqual(names(layout, row: 0), ["B", "D", "F", "G♯"])
        XCTAssertEqual(names(layout, row: 1), ["C♯", "E", "G", "A♯"])
        XCTAssertEqual(names(layout, row: 2), ["D♯", "F♯", "A", "C"])
        // The C row of a bayan is its third row.
        XCTAssertTrue(layout.row(2).contains { AccordionLayout.name(of: $0.push) == "C" })
        XCTAssertFalse(layout.row(0).contains { AccordionLayout.name(of: $0.push) == "C" })
    }

    func testEachRowClimbsByMinorThirds() {
        for system in [AccordionSystem.cSystem, .bSystem] {
            for rows in AccordionLayout.chromaticRowChoices {
                let layout = AccordionLayout(system: system, rows: rows)
                XCTAssertEqual(layout.rows, rows)
                XCTAssertEqual(layout.buttons.count, rows * 10)
                for row in 0..<rows {
                    let notes = layout.row(row).map(\.push)
                    XCTAssertEqual(zip(notes.dropFirst(), notes).map { $0 - $1 }, Array(repeating: 3, count: 9))
                }
                XCTAssertTrue(layout.buttons.allSatisfy { !$0.isBisonoric })
            }
        }
    }

    /// Rows 4 and 5 repeat rows 1 and 2: the same notes, one button further along each.
    func testFiveRowsRepeatTheFirstTwo() {
        for system in [AccordionSystem.cSystem, .bSystem] {
            let layout = AccordionLayout(system: system, rows: 5)
            for (outer, inner) in [(0, 3), (1, 4)] {
                let outerNames = layout.row(outer).map { AccordionLayout.name(of: $0.push) }
                let innerNames = layout.row(inner).map { AccordionLayout.name(of: $0.push) }
                XCTAssertEqual(Set(outerNames), Set(innerNames), "\(system) row \(inner + 1)")
                // The repeated button lies one stagger step further along, so a finger moving
                // straight down the board meets the same diminished chord.
                XCTAssertEqual(Array(innerNames.prefix(8)), Array(outerNames.dropFirst(system == .cSystem ? 1 : 2).prefix(8)))
            }
        }
    }

    /// The step from a button to the nearer of its neighbours in the next row down is a semitone: up
    /// on the C-system, down on the B-system (whose semitones climb up and to the right).
    func testSemitoneDiagonals() {
        let c = AccordionLayout(system: .cSystem, rows: 5)
        let b = AccordionLayout(system: .bSystem, rows: 5)
        for row in 0..<4 {
            for column in 0..<10 {
                guard let here = c.row(row).first(where: { $0.column == column }) else { continue }
                // Half a button to the right, in the row below.
                if let next = c.row(row + 1).first(where: { $0.position == here.position + 0.5 }) {
                    XCTAssertEqual(next.push - here.push, 1)
                }
                let there = b.row(row).first { $0.column == column }!
                // Half a button to the left, in the row below.
                if let next = b.row(row + 1).first(where: { $0.position == there.position - 0.5 }) {
                    XCTAssertEqual(next.push - there.push, -1)
                }
            }
        }
    }

    /// Three rows hold every note: the chromatic scale from the lowest button runs without a gap.
    func testThreeRowsAreChromatic() {
        for system in [AccordionSystem.cSystem, .bSystem] {
            let layout = AccordionLayout(system: system, rows: 3)
            let all = layout.buttons.map(\.push)
            XCTAssertEqual(Set(all).count, all.count, "\(system) repeats no note")
            // Between the highest first button and the lowest last button of the rows, every note.
            let low = (0..<3).map { layout.row($0).first!.push }.max()!
            let high = (0..<3).map { layout.row($0).last!.push }.min()!
            XCTAssertTrue((low...high).allSatisfy(Set(all).contains), "\(system) has no gaps")
            XCTAssertGreaterThanOrEqual(high - low, 23, "close to two octaves unbroken")
        }
    }
}

final class DiatonicLayoutTests: XCTestCase {
    func testGCMelodeon() {
        let layout = AccordionLayout(system: .diatonicGC, rows: 5)
        XCTAssertEqual(layout.rows, 2, "a melodeon always has two rows")
        let c = layout.row(1)
        XCTAssertEqual(c.map(\.push), [52, 55, 60, 64, 67, 72, 76, 79, 84, 88])
        XCTAssertEqual(c.map(\.pull), [55, 59, 62, 65, 69, 71, 74, 77, 81, 83])
        XCTAssertEqual(c.map { AccordionLayout.name(of: $0.pull) }, ["G", "B", "D", "F", "A", "B", "D", "F", "A", "B"])
        let g = layout.row(0)
        XCTAssertEqual(g.map { AccordionLayout.name(of: $0.push) }, ["B", "D", "G", "B", "D", "G", "B", "D", "G", "B"])
        XCTAssertEqual(g.map { AccordionLayout.name(of: $0.pull) }, ["D", "F♯", "A", "C", "E", "F♯", "A", "C", "E", "F♯"])
        XCTAssertEqual(g[2].push, 55, "the G row's home button is G3")
        XCTAssertEqual(c[2].push, 60, "the C row's home button is middle C")
        XCTAssertTrue(layout.buttons.allSatisfy(\.isBisonoric))
        XCTAssertEqual(c[2].note(.push), 60)
        XCTAssertEqual(c[2].note(.pull), 62)
    }
}

final class MacKeyTests: XCTestCase {
    func testKeysAreUniqueAndTen() {
        for row in MacKeyboard.rows { XCTAssertEqual(row.count, MacKeyboard.columns) }
        let codes = MacKeyboard.rows.flatMap { $0 }.map(\.code)
        XCTAssertEqual(Set(codes).count, codes.count)
    }

    func testChromaticKeys() {
        let layout = AccordionLayout(system: .cSystem, rows: 3)
        // 1 Q A 2 W S … zig-zag up the chromatic scale.
        let run = ["1", "Q", "A", "2", "W", "S", "3", "E", "D"].map { label in
            MacKeyboard.rows.flatMap { $0 }.first { $0.label == label }!.code
        }
        XCTAssertEqual(run.map { layout.button(forKey: $0)?.push }, Array(48...56))
        // The ZXCV row is free on a three-row box…
        XCTAssertNil(layout.button(forKey: 0x06))
        // …and plays row 4 on a five-row box.
        let five = AccordionLayout(system: .cSystem, rows: 5)
        XCTAssertEqual(five.button(forKey: 0x06)?.push, 51, "Z plays row 4, D♯3")
        XCTAssertEqual(five.row(4).compactMap(\.key).count, 0, "row 5 is played with the mouse")
    }

    func testBayanKeys() {
        let layout = AccordionLayout(system: .bSystem, rows: 3)
        // A W 3 S E 4 … climbs up and to the right.
        let run = ["A", "W", "3", "S", "E", "4"].map { label in
            MacKeyboard.rows.flatMap { $0 }.first { $0.label == label }!.code
        }
        XCTAssertEqual(run.map { layout.button(forKey: $0)?.push }, Array(51...56))
        XCTAssertEqual(layout.button(forKey: 0x12)?.push, 47, "1 plays B2")
    }

    func testMelodeonKeys() {
        let layout = AccordionLayout(system: .diatonicGC)
        XCTAssertNil(layout.button(forKey: 0x12), "the number row is free")
        XCTAssertNil(layout.button(forKey: 0x06), "the ZXCV row is free")
        XCTAssertEqual(layout.button(forKey: 0x0E)?.push, 55, "E is the G row's home button")
        XCTAssertEqual(layout.button(forKey: 0x02)?.push, 60, "D is the C row's home button")
        XCTAssertEqual(layout.button(forKey: 0x02)?.pull, 62)
    }
}

final class OctaveTests: XCTestCase {
    func testOctaveShiftsEveryButton() {
        let home = AccordionLayout(system: .cSystem)
        let up = AccordionLayout(system: .cSystem, octave: 1)
        XCTAssertEqual(zip(up.buttons, home.buttons).map { $0.push - $1.push }, Array(repeating: 12, count: 30))
        XCTAssertEqual(up.octave, 1)
    }

    func testOctaveStaysOnTheKeys() {
        for system in AccordionSystem.allCases {
            for rows in [3, 5] {
                let range = AccordionLayout(system: system, rows: rows).octaveRange
                XCTAssertTrue(range.contains(0))
                XCTAssertGreaterThanOrEqual(range.count, 3, "at least an octave each way")
                for octave in [-9, range.lowerBound, range.upperBound, 9] {
                    let layout = AccordionLayout(system: system, rows: rows, octave: octave)
                    XCTAssertTrue(range.contains(layout.octave))
                    XCTAssertTrue(AccordionLayout.playableNotes.contains(layout.noteRange.lowerBound))
                    XCTAssertTrue(AccordionLayout.playableNotes.contains(layout.noteRange.upperBound))
                }
            }
        }
    }

    func testNames() {
        XCTAssertEqual(AccordionLayout.fullName(of: 60), "C4")
        XCTAssertEqual(AccordionLayout.fullName(of: 61), "C♯4")
        XCTAssertEqual(AccordionLayout.fullName(of: 47), "B2")
        XCTAssertTrue(AccordionLayout.isAccidental(61))
        XCTAssertFalse(AccordionLayout.isAccidental(64))
    }

    func testUnknownRowCountIsThree() {
        XCTAssertEqual(AccordionLayout(system: .bSystem, rows: 4).rows, 3)
    }
}

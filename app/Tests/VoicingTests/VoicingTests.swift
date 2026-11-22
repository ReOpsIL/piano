@testable import Voicing
import XCTest

final class VoicingCurveTests: XCTestCase {
    func testWeightIsOneAtTheKeyAndNothingBeyondTheReach() {
        XCTAssertEqual(VoicingCurve.weight(distance: 0, reach: 0), 1)
        XCTAssertEqual(VoicingCurve.weight(distance: 1, reach: 0), 0)
        XCTAssertEqual(VoicingCurve.weight(distance: 0, reach: 5), 1)
        XCTAssertEqual(VoicingCurve.weight(distance: 6, reach: 5), 0)
        XCTAssertEqual(VoicingCurve.weight(distance: -3, reach: 5), VoicingCurve.weight(distance: 3, reach: 5))
        for d in 1...5 {
            XCTAssertLessThan(VoicingCurve.weight(distance: d, reach: 5), VoicingCurve.weight(distance: d - 1, reach: 5))
            XCTAssertGreaterThan(VoicingCurve.weight(distance: d, reach: 5), 0)
        }
    }

    func testReachZeroChangesOneKeyOnly() {
        let edited = VoicingCurve.edit(VoicingCurve.neutral, key: 39, to: 0.5, reach: 0)
        XCTAssertEqual(edited[39], 0.5)
        XCTAssertEqual(edited.filter { $0 != 0 }.count, 1)
    }

    func testAnEditBlendsIntoTheNeighboursAndStopsAtTheReach() {
        let edited = VoicingCurve.edit(VoicingCurve.neutral, key: 39, to: 0.8, reach: 4)
        XCTAssertEqual(edited[39], 0.8)
        XCTAssertEqual(edited[35], edited[43], "symmetric")
        XCTAssertGreaterThan(edited[38], edited[37])
        XCTAssertGreaterThan(edited[35], 0)
        XCTAssertEqual(edited[34], 0)
        XCTAssertEqual(edited[44], 0)
    }

    func testAnEditIsRelativeToWhatIsThere() {
        var curve = VoicingCurve.edit(VoicingCurve.neutral, key: 40, to: 0.4, reach: 6)
        let neighbourBefore = curve[42]
        curve = VoicingCurve.edit(curve, key: 40, to: 0.6, reach: 6)
        XCTAssertEqual(curve[40], 0.6, accuracy: 1e-6)
        // The neighbour moved by its share of the +0.2, keeping the earlier work.
        XCTAssertEqual(curve[42], neighbourBefore + 0.2 * VoicingCurve.weight(distance: 2, reach: 6), accuracy: 1e-6)
    }

    func testEditsStayWithinRangeAndAtTheEnds() {
        let top = VoicingCurve.edit(VoicingCurve.neutral, key: 87, to: 3, reach: 10)
        XCTAssertEqual(top[87], 1)
        XCTAssertTrue(top.allSatisfy { $0 <= 1 && $0 >= -1 })
        let bottom = VoicingCurve.edit(VoicingCurve.neutral, key: 0, to: -1, reach: 3)
        XCTAssertEqual(bottom[0], -1)
        XCTAssertEqual(bottom[4], 0)
        XCTAssertEqual(VoicingCurve.edit(VoicingCurve.neutral, key: 88, to: 1, reach: 3), VoicingCurve.neutral)
    }

    func testResetUndoesAnEditWithTheSameReach() {
        let edited = VoicingCurve.edit(VoicingCurve.neutral, key: 50, to: -0.7, reach: 3)
        let reset = VoicingCurve.reset(edited, key: 50, reach: 3)
        XCTAssertEqual(reset[50], 0)
        XCTAssertTrue(reset.allSatisfy { abs($0) < 0.35 })
    }

    func testSmoothingEvensOutWithoutMovingAFlatCurve() {
        let flat = [Float](repeating: 0.3, count: 88)
        XCTAssertEqual(VoicingCurve.smoothed(flat), flat)
        let spike = VoicingCurve.edit(VoicingCurve.neutral, key: 30, to: 1, reach: 0)
        let smooth = VoicingCurve.smoothed(spike)
        XCTAssertEqual(smooth[30], 0.5)
        XCTAssertEqual(smooth[29], 0.25)
        XCTAssertEqual(smooth.reduce(0, +), 1, accuracy: 1e-6, "the total is kept")
    }

    func testHandlesAreThePeaksAndDips() {
        var curve = VoicingCurve.edit(VoicingCurve.neutral, key: 20, to: 0.6, reach: 5)
        curve = VoicingCurve.edit(curve, key: 60, to: -0.4, reach: 3)
        XCTAssertEqual(VoicingCurve.handles(curve), [20, 60])
        XCTAssertEqual(VoicingCurve.handles(VoicingCurve.neutral), [])
    }

    func testKeyNames() {
        XCTAssertEqual(VoicingCurve.keyName(0), "A0")
        XCTAssertEqual(VoicingCurve.keyName(39), "C4")
        XCTAssertEqual(VoicingCurve.keyName(40), "C#4")
        XCTAssertEqual(VoicingCurve.keyName(87), "C8")
    }
}

final class PatchVoicingTests: XCTestCase {
    func testNeutralCurvesAreNotKept() {
        var voicing = PatchVoicing()
        voicing.set(VoicingCurve.neutral, for: "level")
        XCTAssertTrue(voicing.isNeutral)
        voicing.set(VoicingCurve.edit(VoicingCurve.neutral, key: 3, to: 0.5, reach: 0), for: "level")
        XCTAssertFalse(voicing.isNeutral)
        XCTAssertEqual(voicing.amounts(for: "level")[3], 0.5)
        XCTAssertEqual(voicing.amounts(for: "hardness"), VoicingCurve.neutral)
    }

    func testRoundTripsAsAPlainDictionaryAndRepairsLengths() throws {
        let json = #"{"sustain":[0.5,0.25],"tuning":[]}"#.data(using: .utf8)!
        let voicing = try JSONDecoder().decode(PatchVoicing.self, from: json)
        XCTAssertEqual(voicing.amounts(for: "sustain").count, 88)
        XCTAssertEqual(voicing.amounts(for: "sustain")[1], 0.25)
        XCTAssertNil(voicing.curves["tuning"], "an empty curve is neutral")
        let again = try JSONDecoder().decode(PatchVoicing.self, from: JSONEncoder().encode(voicing))
        XCTAssertEqual(again, voicing)
    }
}

final class VoicingQuantityTests: XCTestCase {
    private let level = VoicingQuantity(index: 0, id: "level", name: "Level", group: "Output", unit: "dB", details: "",
                                        low: -12, neutral: 0, high: 12, isLog: false)
    private let sustain = VoicingQuantity(index: 10, id: "sustain", name: "Sustain", group: "Strings", unit: "x",
                                          details: "", low: 0.33, neutral: 1, high: 3, isLog: true)
    private let hardness = VoicingQuantity(index: 2, id: "hardness", name: "Hardness", group: "Hammer", unit: "",
                                           details: "", low: -0.5, neutral: 0, high: 0.5, isLog: false)

    func testValuesAndTheirInverse() {
        XCTAssertEqual(level.value(at: 0.5), 6)
        XCTAssertEqual(sustain.value(at: 1), 3, accuracy: 1e-9)
        XCTAssertEqual(sustain.value(at: 0), 1)
        XCTAssertEqual(sustain.value(at: 0.5), sqrt(3), accuracy: 1e-9)
        for amount: Float in [-1, -0.4, 0, 0.3, 1] {
            XCTAssertEqual(level.amount(for: level.value(at: amount)), amount, accuracy: 1e-6)
            XCTAssertEqual(sustain.amount(for: sustain.value(at: amount)), amount, accuracy: 1e-6)
        }
    }

    func testFormatting() {
        XCTAssertEqual(level.format(0), "0.0 dB")
        XCTAssertEqual(level.format(0.25), "+3.0 dB")
        XCTAssertEqual(level.format(-0.5), "−6.0 dB")
        XCTAssertEqual(sustain.format(0), "×1.00")
        XCTAssertEqual(hardness.format(0.5), "+0.25")
        XCTAssertEqual(hardness.format(0), "0.00")
    }
}

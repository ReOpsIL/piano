import Testing
@testable import Hammerklavier

@Suite struct KeyboardTouchTests {
    @Test func normalPassesVelocitiesUnchanged() {
        let table = KeyboardTouch().table()
        #expect(table == (0..<128).map { UInt8($0) })
    }

    @Test func everyTouchRisesKeepsZeroAndNeverSilencesAKey() {
        let fitted = KeyboardTouch.fitted(soft: [40, 42, 38], medium: [70, 72], loud: [100, 104])
        let touches = KeyboardTouch.Kind.allCases.map { KeyboardTouch(kind: $0) } + [fitted].compactMap { $0 }
        for touch in touches {
            let table = touch.table()
            #expect(table.count == 128)
            #expect(table[0] == 0)
            for input in 1..<128 {
                #expect(table[input] >= 1)
                if input > 1 { #expect(table[input] >= table[input - 1], "\(touch.kind) falls at \(input)") }
            }
            #expect(table[127] == 127)
        }
    }

    @Test func lightIsLouderAndHeavyQuieterInTheMiddle() {
        let light = KeyboardTouch(kind: .light).table()[64]
        let heavy = KeyboardTouch(kind: .heavy).table()[64]
        #expect(light > 64)
        #expect(heavy < 64)
    }

    @Test func aFitPutsThePlayersTouchOnTheTargets() throws {
        // A heavy keyboard: this player sends 40 playing softly, 70 normally and 100 loudly.
        let touch = try #require(KeyboardTouch.fitted(soft: [39, 40, 41, 40, 90, 40],
                                                     medium: [70, 69, 71, 70, 70, 70],
                                                     loud: [100, 101, 99, 100, 100, 100]))
        #expect(touch.hasFit)
        let table = touch.table()
        let t = KeyboardTouch.targets
        #expect(Int(table[40]) == t.soft)
        #expect(Int(table[70]) == t.medium)
        #expect(Int(table[100]) == t.loud)
    }

    @Test func aFitPlayedOutOfOrderStillRises() throws {
        let touch = try #require(KeyboardTouch.fitted(soft: [80], medium: [80], loud: [30]))
        #expect(touch.soft < touch.medium && touch.medium < touch.loud)
        let table = touch.table()
        for input in 2..<128 { #expect(table[input] >= table[input - 1]) }
    }

    @Test func aFitNeedsEveryStep() {
        #expect(KeyboardTouch.fitted(soft: [], medium: [60], loud: [100]) == nil)
    }

    @Test func splineDoesNotOvershoot() {
        let spline = MonotoneSpline(xs: [0, 10, 11, 127], ys: [0, 60, 61, 127])
        var previous = -1.0
        for step in 0...1270 {
            let value = spline.value(Double(step) / 10)
            #expect(value >= previous - 1e-9)
            #expect(value <= 127 + 1e-9)
            previous = value
        }
    }
}

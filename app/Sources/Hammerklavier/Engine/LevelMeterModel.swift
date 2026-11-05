import Foundation
import Observation

/// Stereo peak meter state with display ballistics.
///
/// The engine already reports a decaying peak, but its decay is tuned for
/// DSP purposes. For display we add classic PPM-style ballistics in the dB
/// domain: an instant attack (so transients are never missed), a constant
/// release in dB/s (which looks linear on a dB-scaled bar, i.e. "smooth"),
/// and a separate peak-hold marker that sticks for `holdTime` and then falls.
@MainActor
@Observable
final class LevelMeterModel {
    /// Displayed levels in dBFS.
    private(set) var left: Float = LevelMeterModel.floor
    private(set) var right: Float = LevelMeterModel.floor
    /// Peak-hold markers in dBFS.
    private(set) var holdLeft: Float = LevelMeterModel.floor
    private(set) var holdRight: Float = LevelMeterModel.floor

    /// Bottom of the meter scale.
    static let floor: Float = -60
    /// Top of the meter scale (a little headroom above 0 dBFS to show overs).
    static let ceiling: Float = 3

    private static let releaseDBPerSecond: Float = 26
    private static let holdTime: Double = 1.4
    private static let holdFallDBPerSecond: Float = 18

    @ObservationIgnored private var holdAgeLeft: Double = 0
    @ObservationIgnored private var holdAgeRight: Double = 0

    /// Maps a dBFS value to a 0...1 bar fraction.
    static func fraction(_ db: Float) -> Double {
        Double((db - floor) / (ceiling - floor)).clamped(to: 0...1)
    }

    /// Advances the ballistics by `dt` seconds using fresh linear peaks.
    func update(peakLeft: Float, peakRight: Float, dt: Double) {
        let (l, hl, al) = Self.step(level: left, hold: holdLeft, holdAge: holdAgeLeft, peak: peakLeft, dt: dt)
        let (r, hr, ar) = Self.step(level: right, hold: holdRight, holdAge: holdAgeRight, peak: peakRight, dt: dt)
        holdAgeLeft = al
        holdAgeRight = ar
        // Only publish visible changes (0.1 dB) to avoid redundant redraws at
        // rest — but always publish landing exactly on the floor, so "silent"
        // is observable (the visualiser pauses on it).
        if Self.shouldPublish(l, over: left) { left = l }
        if Self.shouldPublish(r, over: right) { right = r }
        if Self.shouldPublish(hl, over: holdLeft) { holdLeft = hl }
        if Self.shouldPublish(hr, over: holdRight) { holdRight = hr }
    }

    private static func shouldPublish(_ new: Float, over old: Float) -> Bool {
        abs(new - old) > 0.1 || (new == floor && old != floor)
    }

    private static func step(level: Float, hold: Float, holdAge: Double, peak: Float, dt: Double)
        -> (level: Float, hold: Float, holdAge: Double)
    {
        let db = peak > 0 ? max(20 * log10(peak), floor) : floor
        let released = level - releaseDBPerSecond * Float(dt)
        let newLevel = max(db, released, floor)

        var newHold = hold
        var age = holdAge + dt
        if newLevel >= hold {
            newHold = newLevel
            age = 0
        } else if age > holdTime {
            newHold = max(hold - holdFallDBPerSecond * Float(dt), newLevel)
        }
        return (newLevel, newHold, age)
    }
}

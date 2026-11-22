import Foundation

/// The arithmetic of a voicing curve: one amount per key, -1 ... 1, where 0 leaves the key as the
/// patch makes it.
///
/// A voicer never fixes one key in isolation. A hammer that is too bright is softened, and then
/// its neighbours a little, so the change blends into the row instead of leaving a hole. `edit`
/// does that: the key gets the amount asked for, and the keys within `reach` take part of the
/// same change, less the further away they are (a raised cosine). The change is added to what is
/// there, so earlier work on the neighbours is kept, and nothing beyond the reach moves.
public enum VoicingCurve {
    /// Keys of a piano, A0 (index 0) to C8 (index 87).
    public static let keyCount = 88
    /// MIDI note of index 0.
    public static let firstMIDINote = 21
    /// Widest reach offered, in semitones.
    public static let maximumReach = 24

    /// A curve that leaves every key alone.
    public static var neutral: [Float] { Array(repeating: 0, count: keyCount) }

    /// Share of a change at `key` that a key `distance` semitones away takes: 1 at the key, falling
    /// smoothly to nothing just beyond `reach`. With a reach of 0 only the key itself moves.
    public static func weight(distance: Int, reach: Int) -> Float {
        let d = abs(distance)
        if d == 0 { return 1 }
        guard d <= reach else { return 0 }
        return Float(0.5 * (1 + cos(Double.pi * Double(d) / Double(reach + 1))))
    }

    /// `amounts` with `key` set to `target`, its neighbours within `reach` moved by the same change
    /// in proportion to `weight`, and every amount kept within -1 ... 1.
    public static func edit(_ amounts: [Float], key: Int, to target: Float, reach: Int) -> [Float] {
        var result = normalized(amounts)
        guard (0..<keyCount).contains(key) else { return result }
        let reach = max(0, min(reach, maximumReach))
        let delta = clamp(target) - result[key]
        guard delta != 0 else { return result }
        for k in max(0, key - reach)...min(keyCount - 1, key + reach) {
            let w = weight(distance: k - key, reach: reach)
            result[k] = k == key ? clamp(target) : clamp(result[k] + delta * w)
        }
        return result
    }

    /// `amounts` with `key` and its neighbours within `reach` moved back towards neutral, the key
    /// itself all the way.
    public static func reset(_ amounts: [Float], key: Int, reach: Int) -> [Float] {
        var result = normalized(amounts)
        guard (0..<keyCount).contains(key) else { return result }
        let reach = max(0, min(reach, maximumReach))
        for k in max(0, key - reach)...min(keyCount - 1, key + reach) {
            result[k] *= 1 - weight(distance: k - key, reach: reach)
        }
        return result
    }

    /// Evens out a curve, as a voicer evens out a set of hammers: each key moves towards the mean
    /// of its neighbours. The ends are held to their single neighbour, so a curve that is flat
    /// stays flat and a key is never pulled towards a key that is not there.
    public static func smoothed(_ amounts: [Float], passes: Int = 1) -> [Float] {
        var result = normalized(amounts)
        for _ in 0..<max(0, passes) {
            let source = result
            for k in 0..<keyCount {
                let left = source[max(0, k - 1)]
                let right = source[min(keyCount - 1, k + 1)]
                result[k] = 0.25 * left + 0.5 * source[k] + 0.25 * right
            }
        }
        return result
    }

    /// The points worth grabbing on a curve: the keys where it turns (peaks and dips) and is not
    /// neutral. Dragging one moves it with its reach, the way it was probably made.
    public static func handles(_ amounts: [Float], limit: Int = 40) -> [Int] {
        let a = normalized(amounts)
        var keys: [Int] = []
        for k in 0..<keyCount where a[k] != 0 {
            let left = k > 0 ? a[k - 1] : 0
            let right = k < keyCount - 1 ? a[k + 1] : 0
            let peak = a[k] >= left && a[k] >= right && (a[k] > left || a[k] > right)
            let dip = a[k] <= left && a[k] <= right && (a[k] < left || a[k] < right)
            if (a[k] > 0 && peak) || (a[k] < 0 && dip) { keys.append(k) }
        }
        guard keys.count > limit else { return keys }
        // Too many turns (a jagged curve): keep the largest.
        return keys.sorted { abs(a[$0]) > abs(a[$1]) }.prefix(limit).sorted()
    }

    /// True if every key is left alone.
    public static func isNeutral(_ amounts: [Float]) -> Bool {
        amounts.allSatisfy { $0 == 0 }
    }

    /// Exactly `keyCount` amounts within -1 ... 1 (missing keys neutral, non-numbers neutral).
    public static func normalized(_ amounts: [Float]) -> [Float] {
        (0..<keyCount).map { k in k < amounts.count && amounts[k].isFinite ? clamp(amounts[k]) : 0 }
    }

    /// Name of a key by index: "A0", "C#4", "C8".
    public static func keyName(_ key: Int) -> String {
        let names = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]
        let midi = key + firstMIDINote
        return "\(names[((midi % 12) + 12) % 12])\(midi / 12 - 1)"
    }

    private static func clamp(_ value: Float) -> Float { min(max(value, -1), 1) }
}

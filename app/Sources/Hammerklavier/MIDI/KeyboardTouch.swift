import Foundation

/// How the player's keyboard's velocities become the velocities the sounds hear.
///
/// Keyboards differ: one sends 40 for a gentle touch, another 70. A patch's own Velocity Curve
/// shapes how that patch answers, but it cannot know which keyboard plays it. This is set once, for
/// the keyboard, and applied to the hardware's notes before any patch sees them, as Pianoteq and
/// stage pianos do. Notes from the Mac's keys, the screen, takes and the band are left alone.
///
/// A fitted touch passes a smooth curve through three points measured from the player: the
/// velocities they send playing softly, normally and loudly land on `Self.targets`.
struct KeyboardTouch: Codable, Equatable, Sendable {
    /// The four responses on offer.
    enum Kind: String, Codable, CaseIterable, Sendable {
        case light, normal, heavy, fitted

        var title: String {
            switch self {
            case .light: "Light"
            case .normal: "Normal"
            case .heavy: "Heavy"
            case .fitted: "Yours"
            }
        }
    }

    /// The velocities a soft, a normal and a loud touch should reach: pianissimo, mezzo-forte and
    /// fortissimo, with room above for the hardest accent.
    static let targets = (soft: 24, medium: 64, loud: 112)
    /// Light raises a gentle touch, heavy asks for more. Exponents of a power curve.
    private static let lightExponent = 0.7
    private static let heavyExponent = 1.4
    /// The smallest gap kept between the three measured velocities, so the curve stays monotonic.
    private static let minimumGap = 6

    var kind: Kind = .normal
    /// The player's measured velocities, used by `.fitted`.
    var soft = 24
    var medium = 64
    var loud = 112
    /// True once the player has fitted these points, so Yours can be chosen.
    var hasFit = false

    /// Fits the three points from what the player played in each step. The median of each step
    /// is used, so one stray note does not move the curve. Nil if a step has no notes.
    static func fitted(soft: [Int], medium: [Int], loud: [Int]) -> KeyboardTouch? {
        guard let s = median(soft), let m = median(medium), let l = median(loud) else { return nil }
        var touch = KeyboardTouch(kind: .fitted, soft: s, medium: m, loud: l, hasFit: true)
        touch.sanitize()
        return touch
    }

    /// Orders the points and spaces them, so even a calibration played in the wrong order makes
    /// a usable, rising curve.
    mutating func sanitize() {
        let sorted = [soft, medium, loud].map { min(max($0, 1), 126) }.sorted()
        let gap = Self.minimumGap
        let s = min(sorted[0], 126 - 2 * gap)
        let m = min(max(sorted[1], s + gap), 126 - gap)
        let l = min(max(sorted[2], m + gap), 126)
        (soft, medium, loud) = (s, m, l)
    }

    /// The output velocity for each input, 0 to 127. Zero stays zero (a note off in disguise) and
    /// any other input gives at least 1, so no key is ever silenced.
    func table() -> [UInt8] {
        var table = [UInt8](repeating: 0, count: 128)
        let curve: (Double) -> Double
        switch kind {
        case .normal: return (0..<128).map { UInt8($0) }
        case .light: curve = { 127 * pow($0 / 127, Self.lightExponent) }
        case .heavy: curve = { 127 * pow($0 / 127, Self.heavyExponent) }
        case .fitted:
            var touch = self
            touch.sanitize()
            let t = Self.targets
            let spline = MonotoneSpline(
                xs: [0, Double(touch.soft), Double(touch.medium), Double(touch.loud), 127],
                ys: [0, Double(t.soft), Double(t.medium), Double(t.loud), 127])
            curve = spline.value
        }
        for input in 1..<128 {
            table[input] = UInt8(min(127, max(1, curve(Double(input)).rounded())))
        }
        return table
    }

    private static func median(_ values: [Int]) -> Int? {
        guard !values.isEmpty else { return nil }
        let sorted = values.sorted()
        let middle = sorted.count / 2
        return sorted.count.isMultiple(of: 2) ? (sorted[middle - 1] + sorted[middle] + 1) / 2 : sorted[middle]
    }
}

/// A piecewise cubic through rising points that never overshoots between them (Fritsch and
/// Carlson), so a fitted touch cannot make a harder key quieter.
struct MonotoneSpline: Sendable {
    let xs: [Double]
    let ys: [Double]
    private let slopes: [Double]

    /// `xs` must rise strictly and `ys` must not fall.
    init(xs: [Double], ys: [Double]) {
        precondition(xs.count == ys.count && xs.count >= 2)
        self.xs = xs
        self.ys = ys
        let n = xs.count
        var secants = [Double](repeating: 0, count: n - 1)
        for i in 0..<n - 1 {
            let rise: Double = ys[i + 1] - ys[i]
            let run: Double = xs[i + 1] - xs[i]
            secants[i] = rise / run
        }
        var m = [Double](repeating: 0, count: n)
        m[0] = secants[0]
        m[n - 1] = secants[n - 2]
        for i in 1..<n - 1 {
            m[i] = secants[i - 1] * secants[i] <= 0 ? 0 : (secants[i - 1] + secants[i]) / 2
        }
        for i in 0..<n - 1 where secants[i] == 0 {
            m[i] = 0
            m[i + 1] = 0
        }
        for i in 0..<n - 1 where secants[i] != 0 {
            let a: Double = m[i] / secants[i]
            let b: Double = m[i + 1] / secants[i]
            let length: Double = a * a + b * b
            if length > 9 {
                let scale: Double = 3.0 / length.squareRoot()
                m[i] = scale * a * secants[i]
                m[i + 1] = scale * b * secants[i]
            }
        }
        slopes = m
    }

    /// The curve at `x`, held flat outside the points.
    func value(_ x: Double) -> Double {
        if x <= xs[0] { return ys[0] }
        if x >= xs[xs.count - 1] { return ys[ys.count - 1] }
        var i = 0
        while x > xs[i + 1] { i += 1 }
        let h = xs[i + 1] - xs[i]
        let t: Double = (x - xs[i]) / h
        let t2: Double = t * t
        let t3: Double = t2 * t
        let h00: Double = 2 * t3 - 3 * t2 + 1
        let h10: Double = t3 - 2 * t2 + t
        let h01: Double = 3 * t2 - 2 * t3
        let h11: Double = t3 - t2
        let left: Double = h00 * ys[i] + h10 * h * slopes[i]
        let right: Double = h01 * ys[i + 1] + h11 * h * slopes[i + 1]
        return left + right
    }
}

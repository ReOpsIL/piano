/// The band guitarist's grips, ported from `engine/src/band/BandVoicing.cpp` so the fretboard and
/// the band play a chord with the same hand.
///
/// They are real shapes for standard tuning, fretted from a root on the low E or A string and moved
/// up the neck as a player moves a barre. The Open family uses the first-position shapes where a key
/// has one. Jazz uses four-note grips with colour, and Shell keeps only the lowest three strings of
/// those. Keep these tables in step with the engine's.
public enum GripFamily: Int, Sendable, CaseIterable {
    case open, barre, jazz, shell
}

public enum BandGrips {
    /// The open strings the shapes are written for: standard tuning.
    static let open = [40, 45, 50, 55, 59, 64]

    /// A string not played.
    private static let x: Int? = nil

    /// A movable shape: frets relative to the root's, with the root on the E and on the A string.
    private struct Movable {
        let onE: [Int?]
        let onA: [Int?]
    }

    /// Full shapes, in the order of `ChordKind`.
    private static let barre: [Movable] = [
        Movable(onE: [0, 2, 2, 1, 0, 0], onA: [x, 0, 2, 2, 2, 0]),        // major
        Movable(onE: [0, 2, 2, 0, 0, 0], onA: [x, 0, 2, 2, 1, 0]),        // minor
        Movable(onE: [0, 2, 0, 1, 0, 0], onA: [x, 0, 2, 0, 2, 0]),        // 7
        Movable(onE: [0, x, 1, 1, 0, x], onA: [x, 0, 2, 1, 2, 0]),        // maj7
        Movable(onE: [0, 2, 0, 0, 0, 0], onA: [x, 0, 2, 0, 1, 0]),        // m7
        Movable(onE: [0, x, -1, 1, 0, x], onA: [x, 0, 2, 2, 2, 2]),       // 6
        Movable(onE: [0, x, -1, 0, 0, x], onA: [x, 0, 2, 2, 1, 2]),       // m6
        Movable(onE: [0, x, 0, 0, -1, x], onA: [x, 0, 1, 0, 1, x]),       // m7b5
        Movable(onE: [0, x, -1, 0, -1, x], onA: [x, 0, 1, -1, 1, x]),     // dim7
        Movable(onE: [0, 2, 2, 2, 0, 0], onA: [x, 0, 2, 2, 3, 0]),        // sus4
        Movable(onE: [0, 2, 0, 2, 0, 0], onA: [x, 0, 2, 0, 3, 0]),        // 7sus4
        Movable(onE: [0, x, 2, 1, 1, x], onA: [x, 0, 3, 2, 2, x]),        // aug
        Movable(onE: [0, x, 1, 0, 0, x], onA: [x, 0, 2, 1, 1, x]),        // mM7
        Movable(onE: [0, x, 0, 1, 0, 2], onA: [x, 0, -1, 0, 0, 0]),       // 9
        Movable(onE: [0, x, 0, 1, 2, x], onA: [x, 0, -1, 0, 0, 2]),       // 13
        Movable(onE: [0, x, 0, 1, 0, 1], onA: [x, 0, -1, 0, -1, x]),      // 7b9
        Movable(onE: [0, x, 0, 1, x, 3], onA: [x, 0, -1, 0, 1, x]),       // 7#9
        Movable(onE: [0, x, 1, 1, 0, 2], onA: [x, 0, -1, 1, 0, x]),       // maj9
        Movable(onE: [0, x, 0, 0, 0, 2], onA: [x, 0, -2, 0, 0, x]),       // m9
    ]

    /// Close four-note grips for jazz, where the bass has the bottom. Plain chords gain a colour.
    private static let jazz: [Movable] = [
        Movable(onE: [0, x, -1, 1, 0, x], onA: [x, 0, -1, 1, 0, x]),      // major, as a 6 or a maj9
        Movable(onE: [0, x, 0, 0, 0, x], onA: [x, 0, -2, 0, 0, x]),       // minor, as a m7 or a m9
        Movable(onE: [0, x, 0, 1, 0, x], onA: [x, 0, -1, 0, 0, x]),       // 7, and a 9 on the A string
        Movable(onE: [0, x, 1, 1, 0, x], onA: [x, 0, -1, 1, 0, x]),       // maj7
        Movable(onE: [0, x, 0, 0, 0, x], onA: [x, 0, -2, 0, 0, x]),       // m7
        Movable(onE: [0, x, -1, 1, 0, x], onA: [x, 0, -1, 1, 0, x]),      // 6
        Movable(onE: [0, x, -1, 0, 0, x], onA: [x, 0, -2, -1, 0, x]),     // m6
        Movable(onE: [0, x, 0, 0, -1, x], onA: [x, 0, 1, 0, 1, x]),       // m7b5
        Movable(onE: [0, x, -1, 0, -1, x], onA: [x, 0, 1, -1, 1, x]),     // dim7
        Movable(onE: [0, x, 0, 2, 0, x], onA: [x, 0, 0, 0, 0, x]),        // sus4
        Movable(onE: [0, x, 0, 2, 0, x], onA: [x, 0, 0, 0, 0, x]),        // 7sus4
        Movable(onE: [0, x, 2, 1, 1, x], onA: [x, 0, 3, 2, 2, x]),        // aug
        Movable(onE: [0, x, 1, 0, 0, x], onA: [x, 0, 2, 1, 1, x]),        // mM7
        Movable(onE: [0, x, 0, 1, 0, 2], onA: [x, 0, -1, 0, 0, x]),       // 9
        Movable(onE: [0, x, 0, 1, 2, x], onA: [x, 0, -1, 0, 0, 2]),       // 13
        Movable(onE: [0, x, 0, 1, 0, 1], onA: [x, 0, -1, 0, -1, x]),      // 7b9
        Movable(onE: [0, x, 0, 1, x, 3], onA: [x, 0, -1, 0, 1, x]),       // 7#9
        Movable(onE: [0, x, 1, 1, 0, 2], onA: [x, 0, -1, 1, 0, x]),       // maj9
        Movable(onE: [0, x, 0, 0, 0, 2], onA: [x, 0, -2, 0, 0, x]),       // m9
    ]

    /// A first-position shape, in absolute frets.
    private struct OpenShape {
        let root: Int
        let kind: ChordKind
        let frets: [Int?]
    }

    private static let openShapes: [OpenShape] = [
        OpenShape(root: 0, kind: .major, frets: [x, 3, 2, 0, 1, 0]), OpenShape(root: 2, kind: .major, frets: [x, x, 0, 2, 3, 2]),
        OpenShape(root: 4, kind: .major, frets: [0, 2, 2, 1, 0, 0]), OpenShape(root: 5, kind: .major, frets: [x, x, 3, 2, 1, 1]),
        OpenShape(root: 7, kind: .major, frets: [3, 2, 0, 0, 0, 3]), OpenShape(root: 9, kind: .major, frets: [x, 0, 2, 2, 2, 0]),
        OpenShape(root: 2, kind: .minor, frets: [x, x, 0, 2, 3, 1]), OpenShape(root: 4, kind: .minor, frets: [0, 2, 2, 0, 0, 0]),
        OpenShape(root: 9, kind: .minor, frets: [x, 0, 2, 2, 1, 0]), OpenShape(root: 0, kind: .dom7, frets: [x, 3, 2, 3, 1, 0]),
        OpenShape(root: 2, kind: .dom7, frets: [x, x, 0, 2, 1, 2]), OpenShape(root: 4, kind: .dom7, frets: [0, 2, 0, 1, 0, 0]),
        OpenShape(root: 7, kind: .dom7, frets: [3, 2, 0, 0, 0, 1]), OpenShape(root: 9, kind: .dom7, frets: [x, 0, 2, 0, 2, 0]),
        OpenShape(root: 11, kind: .dom7, frets: [x, 2, 1, 2, 0, 2]), OpenShape(root: 2, kind: .min7, frets: [x, x, 0, 2, 1, 1]),
        OpenShape(root: 4, kind: .min7, frets: [0, 2, 0, 0, 0, 0]), OpenShape(root: 9, kind: .min7, frets: [x, 0, 2, 0, 1, 0]),
        OpenShape(root: 0, kind: .maj7, frets: [x, 3, 2, 0, 0, 0]), OpenShape(root: 2, kind: .maj7, frets: [x, x, 0, 2, 2, 2]),
        OpenShape(root: 5, kind: .maj7, frets: [x, x, 3, 2, 1, 0]), OpenShape(root: 7, kind: .maj7, frets: [3, 2, 0, 0, 0, 2]),
        OpenShape(root: 9, kind: .maj7, frets: [x, 0, 2, 1, 2, 0]), OpenShape(root: 4, kind: .sus4, frets: [0, 2, 2, 2, 0, 0]),
        OpenShape(root: 9, kind: .sus4, frets: [x, 0, 2, 2, 3, 0]), OpenShape(root: 2, kind: .sus4, frets: [x, x, 0, 2, 3, 3]),
        OpenShape(root: 0, kind: .maj6, frets: [x, 3, 2, 2, 1, 0]), OpenShape(root: 7, kind: .maj6, frets: [3, 2, 0, 0, 0, 0]),
        OpenShape(root: 9, kind: .dom7Sus4, frets: [x, 0, 2, 0, 3, 0]), OpenShape(root: 4, kind: .dom7Sus4, frets: [0, 2, 0, 2, 0, 0]),
    ]

    /// The shape of `chord` the band's guitarist plays, closest to `handFret` so a hand does not
    /// jump between chords: `voiceChord` in the engine. Frets per string, lowest first, nil for a
    /// string not played. The bass of a slash chord is the bass player's, so it is not in the grip.
    public static func frets(for chord: GuitarChord, family: GripFamily, handFret: Int) -> [Int?] {
        if family == .open, let shape = openShapes.first(where: { $0.root == chord.root && $0.kind == chord.kind }) {
            return shape.frets
        }
        let table = family == .jazz || family == .shell ? jazz : barre
        let shape = table[chord.kind.rawValue]
        // The root's lowest fret for each string, then the octave nearest the hand. Some shapes
        // reach below the root's fret, so they can only go as low as the fret they reach still exists.
        func rootFret(_ frets: [Int?], openClass: Int) -> Int {
            let reach = frets.compactMap { $0 }.reduce(0, min)
            var fret = (chord.root - openClass + 12) % 12
            if fret < max(1, -reach) { fret += 12 }
            return fret
        }
        let fretE = rootFret(shape.onE, openClass: 4)
        let fretA = rootFret(shape.onA, openClass: 9)
        let useE = abs(fretE - handFret) <= abs(fretA - handFret)
        let offset = useE ? fretE : fretA
        var frets = (useE ? shape.onE : shape.onA).map { $0.map { $0 + offset } }
        if family == .shell {
            // Only the three lowest strings: a rhythm player's chop, with no top to get in the way.
            var kept = 0
            for string in frets.indices where frets[string] != nil {
                kept += 1
                if kept > 3 { frets[string] = nil }
            }
        }
        return frets
    }
}

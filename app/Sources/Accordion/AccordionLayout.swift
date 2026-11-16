/// The treble side of a button accordion, which note each button plays, and the Mac key under it.
///
/// **Chromatic systems.** Each row climbs by a minor third (three semitones) from one button to the
/// next, so three rows hold the three diminished-seventh chords and between them every note. The
/// rows are staggered by half a button, and a step from a button to the nearer of its two neighbours
/// in the next row is one semitone:
///
/// * **C-system** (C-griff, western Europe, French musette): the chromatic scale zig-zags down and
///   to the right through rows 1, 2, 3 and back up to row 1. Row 1 holds C, D♯, F♯, A; row 2 C♯, E,
///   G, A♯; row 3 D, F, G♯, B.
/// * **B-system** (B-griff, the Russian bayan, Norway, the Balkans): its mirror image. The scale
///   climbs up and to the right through rows 3, 2, 1. Row 1 holds B, D, F, G♯; row 2 C♯, E, G, A♯;
///   row 3 C, D♯, F♯, A.
///
/// A five-row box adds rows 4 and 5 on the inside, which repeat rows 1 and 2, so a note can be
/// fingered in more than one place.
///
/// The board is drawn in rows from the top, each row half a button to the right of the one above, as
/// a Mac keyboard's rows are. With the rows sheared like that, a button's note is simply
/// `start + 3·column + rowStep·row`: 1 for the C-system (the next row down is a semitone up) and 2
/// for the B-system (the next row down is a whole tone up, so the semitone is up and to the right).
///
/// **Diatonic (melodeon).** Two rows, each a ten-button diatonic scale in the usual pattern: pushing
/// the bellows plays the tonic chord (E G C E G C …), pulling plays the dominant seventh and the sixth
/// (G B D F A B …). The outer row is in G and the inner row in C, a fourth above it. Each button
/// plays a different note on the push and on the pull (bisonoric).
///
/// **Mac keys.** The Mac's rows lend ten keys each. A chromatic box plays from the number row down:
/// row 1 on 1–0, row 2 on Q–P, row 3 on A–;, and a five-row box's row 4 on Z–/. Its row 5 is played
/// with the mouse (it repeats row 2, which is on Q–P). The ZXCV row is left free on a three-row box,
/// so the keys there keep their usual work. A melodeon plays its outer row on Q–P and its inner row
/// on A–;, which leaves the number row and ZXCV row free.
public struct AccordionLayout: Hashable, Sendable {
    public let system: AccordionSystem
    /// Rows drawn: 3 or 5 for a chromatic box, 2 for a melodeon.
    public let rows: Int
    /// Octaves up (or down, negative) from the system's home range.
    public let octave: Int
    /// Every button, row by row from the top, left to right.
    public let buttons: [AccordionButton]

    /// Row counts a chromatic box comes in.
    public static let chromaticRowChoices = [3, 5]
    /// Buttons in each row.
    public static let columns = MacKeyboard.columns
    /// The notes a key may play: the 88 keys, A0 to C8.
    public static let playableNotes = 21...108

    /// The layout of `system` with `rows` rows (ignored for a melodeon, which always has two; an
    /// unknown count becomes three), shifted by `octave` octaves within `octaveRange`.
    public init(system: AccordionSystem, rows: Int = 3, octave: Int = 0) {
        let rowCount = system.isChromatic ? (Self.chromaticRowChoices.contains(rows) ? rows : 3) : 2
        let range = Self.octaveRange(system: system, rows: rowCount)
        let octave = min(max(octave, range.lowerBound), range.upperBound)
        self.system = system
        self.rows = rowCount
        self.octave = octave
        self.buttons = Self.makeButtons(system: system, rows: rowCount, transpose: 12 * octave)
    }

    /// The button under a Mac key, if the key plays one.
    public func button(forKey code: UInt16) -> AccordionButton? {
        buttons.first { $0.key?.code == code }
    }

    /// The buttons of one row, left to right.
    public func row(_ index: Int) -> [AccordionButton] { buttons.filter { $0.row == index } }

    /// Width of the board in button widths: the columns plus the stagger of the lowest row.
    public var width: Double { Double(Self.columns) + Self.stagger * Double(rows - 1) }

    /// How far each row sits to the right of the one above, in button widths.
    public static let stagger = 0.5

    /// The octave shifts that keep every button on the 88 keys.
    public var octaveRange: ClosedRange<Int> { Self.octaveRange(system: system, rows: rows) }

    /// Lowest and highest notes the board plays, on either bellows direction.
    public var noteRange: ClosedRange<Int> {
        let notes = buttons.flatMap { [$0.push, $0.pull] }
        return (notes.min() ?? 60)...(notes.max() ?? 60)
    }

    private static func octaveRange(system: AccordionSystem, rows: Int) -> ClosedRange<Int> {
        let notes = makeButtons(system: system, rows: rows, transpose: 0).flatMap { [$0.push, $0.pull] }
        let low = notes.min() ?? 60, high = notes.max() ?? 60
        let down = (low - playableNotes.lowerBound) / 12
        let up = (playableNotes.upperBound - high) / 12
        return -down...up
    }

    private static func makeButtons(system: AccordionSystem, rows: Int, transpose: Int) -> [AccordionButton] {
        var buttons: [AccordionButton] = []
        for row in 0..<rows {
            let keys = macRow(system: system, row: row).map { MacKeyboard.rows[$0] }
            for column in 0..<columns {
                let (push, pull) = notes(system: system, row: row, column: column)
                buttons.append(AccordionButton(
                    row: row, column: column, position: Double(column) + stagger * Double(row) + 0.5,
                    push: push + transpose, pull: pull + transpose, key: keys?[column]))
            }
        }
        return buttons
    }

    /// The Mac row (0 = number row) that plays a board row, if one does.
    static func macRow(system: AccordionSystem, row: Int) -> Int? {
        let macRow = system.isChromatic ? row : row + 1
        return macRow < MacKeyboard.rows.count ? macRow : nil
    }

    /// Push and pull notes of one button at the home octave.
    private static func notes(system: AccordionSystem, row: Int, column: Int) -> (Int, Int) {
        switch system {
        case .cSystem:
            // Row 1 starts on C3 and holds C, D♯, F♯, A; each row down is a semitone up.
            let note = 48 + 3 * column + row
            return (note, note)
        case .bSystem:
            // Row 1 starts on B2 and holds B, D, F, G♯; each row down is a whole tone up, so row 3
            // holds C, D♯, F♯, A, and the semitone runs up and to the right.
            let note = 47 + 3 * column + 2 * row
            return (note, note)
        case .diatonicGC:
            // Outer row in G, inner row in C a fourth higher, on the push the tonic chord.
            let tonic = row == 0 ? 55 : 60
            return (tonic + melodeonPush[column], tonic + melodeonPull[column])
        }
    }

    /// A ten-button melodeon row on the push, in semitones from the tonic of its third button.
    static let melodeonPush = [-8, -5, 0, 4, 7, 12, 16, 19, 24, 28]
    /// The same row on the pull: the dominant seventh with the sixth (G B D F A B … in C).
    static let melodeonPull = [-5, -1, 2, 5, 9, 11, 14, 17, 21, 23]

    /// The name of a note's pitch class, with sharps as accordion charts print them: "C", "C♯".
    public static func name(of note: Int) -> String {
        names[((note % 12) + 12) % 12]
    }

    /// A note's name with its octave, middle C being C4: "C♯4".
    public static func fullName(of note: Int) -> String {
        "\(name(of: note))\(Int((Double(note) / 12).rounded(.down)) - 1)"
    }

    /// Whether a note is one of the black keys of a piano (a sharp or flat), which an accordion's
    /// buttons show in black as well.
    public static func isAccidental(_ note: Int) -> Bool {
        [1, 3, 6, 8, 10].contains(((note % 12) + 12) % 12)
    }

    private static let names = ["C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B"]
}

/// One button of the treble side.
public struct AccordionButton: Hashable, Sendable, Identifiable {
    /// Row from the top, from 0.
    public let row: Int
    /// Place in its row from the left, from 0.
    public let column: Int
    /// Horizontal centre on the board, in button widths from its left edge.
    public let position: Double
    /// The note on the push, and on the pull (the same on a chromatic box).
    public let push: Int
    public let pull: Int
    /// The Mac key that plays it, if one does.
    public let key: MacKeyboard.Key?

    public var id: Int { row * 100 + column }

    /// The note the button plays with the bellows going this way.
    public func note(_ bellows: Bellows) -> Int { bellows == .push ? push : pull }

    /// Whether the button plays a different note on the push and the pull.
    public var isBisonoric: Bool { push != pull }
}

/// Which way the bellows move, which on a melodeon picks each button's note.
public enum Bellows: Sendable {
    case push, pull
}

/// The button systems on offer.
public enum AccordionSystem: String, CaseIterable, Identifiable, Sendable {
    case cSystem = "c"
    case bSystem = "b"
    case diatonicGC = "gc"

    public var id: String { rawValue }

    /// The name a player knows it by.
    public var title: String {
        switch self {
        case .cSystem: "C-system"
        case .bSystem: "B-system (bayan)"
        case .diatonicGC: "Diatonic G/C"
        }
    }

    /// Every note in rows of minor thirds, the same on push and pull.
    public var isChromatic: Bool { self != .diatonicGC }
}
